/*
 * Copyright (C) 2024 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "src/tracing/service/async_tracing_session.h"

#include "perfetto/base/logging.h"
#include "src/tracing/service/async_consumer.h"
#include "src/tracing/service/async_producer.h"
#include "src/tracing/service/trace_buffer.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/perfetto/tracing_service_event.pbzero.h"

namespace perfetto {

void AsyncTracingSession::On(M_Session_CopyProducerPageIntoLogBuffer msg) {
  for (auto& c : msg.commits) {
    auto it = buffers_.find(c->buffer_id);
    if (it == buffers_.end()) {
      PERFETTO_DFATAL("something went wrong");  // TODO err msf
      continue;
    }
    it->second->CopyChunkUntrusted(c->producer_id, c->client_identity,
                                   c->writer_id, c->chunk_id, c->num_fragments,
                                   c->chunk_flags, c->chunk_complete, c->data,
                                   c->data_size);
  }
  // TODO apply patches.
}

// This message is sent by TracingService::UnregisterDataSource. Here we want
// to find all the instances associated with the DS name (there can be more than
// one) and stop + remove them.
void AsyncTracingSession::On(M_Session_UnregisterDataSource msg) {
  bool removed = false;
  for (auto it = ds_instances_.begin(); it != ds_instances_.end();) {
    if (it->producer == msg.producer && it->data_source_name == msg.ds_name) {
      if (it->state != DataSourceInstance::STOPPED) {
        if (it->state != DataSourceInstance::STOPPING) {
          StopDataSourceInstance(&*it, /* disable_immediately = */ false);
        }
        // Mark the instance as stopped immediately, since we are
        // unregistering it below.
        //
        //  The StopDataSourceInstance above might have set the state to
        //  STOPPING so this condition isn't an else.
        if (it->state == DataSourceInstance::STOPPING)
          NotifyDataSourceStopped(&*it);
      }
      it = ds_instances_.erase(it);
      removed = true;
    } else {
      ++it;
    }
  }  // for(ds_instances)

  // Edge case: When we unregister a data source during start of tracing, there
  // is a chance that the DS being unregistered was the last one being awaited
  // for start ACKs. So we re-run the "did all the (eemaining) DS start?" logic
  // to deal with it.
  if (removed)
    MaybeNotifyAllDataSourcesStarted();
}

void AsyncTracingSession::On(M_Session_NotifyDataSourceStopped msg) {
  for (DataSourceInstance& ds : ds_instances_) {
    if (ds.producer == msg.producer && ds.instance_id == msg.instance_id) {
      NotifyDataSourceStopped(&ds);
    }
  }
}

void AsyncTracingSession::On(M_Session_QueryState msg) {
  TracingServiceState::TracingSession session;
  session.set_id(id_);
  session.set_consumer_uid(static_cast<int>(consumer_uid_));
  session.set_duration_ms(config_.duration_ms());
  session.set_num_data_sources(
      static_cast<uint32_t>(data_source_instances_.size()));
  session.set_unique_session_name(config_.unique_session_name());
  if (config_.has_bugreport_score())
    session.set_bugreport_score(config_.bugreport_score());
  if (config_.has_bugreport_filename())
    session.set_bugreport_filename(config_.bugreport_filename());
  for (const auto& snap_kv : initial_clock_snapshot_) {
    if (snap_kv.clock_id == protos::pbzero::BUILTIN_CLOCK_REALTIME)
      session.set_start_realtime_ns(static_cast<int64_t>(snap_kv.timestamp));
  }
  for (const auto& buf : config_.buffers())
    session.add_buffer_size_kb(buf.size_kb());

  switch (state_) {
    case State::DISABLED:
      session.set_state("DISABLED");
      break;
    case State::CONFIGURED:
      session.set_state("CONFIGURED");
      break;
    case State::STARTED:
      session.set_is_started(true);
      session.set_state("STARTED");
      break;
    case State::DISABLING_WAITING_STOP_ACKS:
      session.set_state("STOP_WAIT");
      break;
    case State::CLONED_READ_ONLY:
      session.set_state("CLONED_READ_ONLY");
      break;
  }
  msg.reply.Send(M_Session_QueryState_Reply(std::move(session)));
}

// This function is called in two cases:
// 1. During a graceful stop, when the producer actually notifies us about the
//    fact that its data sources have succesfully stopped.
// 2. When a producer abruptedly disconnects, which in turn causes an
//    UnregisterDataSource.
void AsyncTracingSession::NotifyDataSourceStopped(DataSourceInstance* ds) {
  if (ds->state != DataSourceInstance::STOPPING) {
    PERFETTO_ELOG("Stopped data source instance in incorrect state: %d",
                  ds->state);
    return;
  }
  ds->state = DataSourceInstance::STOPPED;

  NotifyDataSourceInstanceStateChangeToConsumer(ds);

  bool all_stoped =
      std::all_of(ds_instances_.begin(), ds_instances_.end(),
                  [](const DataSourceInstance& ds) {
                    return ds.state == DataSourceInstance::STOPPED;
                  });

  if (all_stoped && state_ == DISABLING_WAITING_STOP_ACKS) {
    // All data sources acked the termination.
    // DisableTracingNotifyConsumerAndFlushFile();
  }
}

void AsyncTracingSession::StopDataSourceInstance(DataSourceInstance* ds,
                                                 bool disable_immediately) {
  // TODO do we still need the disable_immediately logic?
  if (ds->will_notify_on_stop && !disable_immediately) {
    ds->state = DataSourceInstance::STOPPING;
  } else {
    ds->state = DataSourceInstance::STOPPED;
  }
  NotifyDataSourceInstanceStateChangeToConsumer(ds);
  ds->producer.Send(M_Prd_StopDataSource(ds->instance_id));
}

void AsyncTracingSession::NotifyDataSourceInstanceStateChangeToConsumer(
    DataSourceInstance* ds) {
  if (ds->state != DataSourceInstance::CONFIGURED &&
      ds->state != DataSourceInstance::STARTED &&
      ds->state != DataSourceInstance::STOPPED) {
    return;
  }
  M_Consumer_DataSourceInstanceStateChange msg;
  msg.ds_name = ds->data_source_name;
  // Figure out how we plumb producer name to here. I start thinking that each
  // AsyncTask should be able to carry a set of immutable properties stored in
  // the ControlBlock, so they are always accessible through the handle from any
  // thread (because of immutability) even when the actual task is gone.
  // msg.producer_name = TODO;
  msg.state = ds->state == DataSourceInstance::STARTED
                  ? M_Consumer_DataSourceInstanceStateChange::STARTED
                  : M_Consumer_DataSourceInstanceStateChange::STOPPED;
  consumer_.Send(std::move(msg));
}

void AsyncTracingSession::MaybeNotifyAllDataSourcesStarted() {
  bool all_started =
      std::all_of(ds_instances_.begin(), ds_instances_.end(),
                  [](const DataSourceInstance& ds) {
                    return ds.state == DataSourceInstance::STARTED;
                  });

  if (!all_started)
    return;

  // In some rare cases, we can get in this state more than once. Consider the
  // following scenario: 3 data sources are registered -> trace starts ->
  // all 3 data sources ack -> OnAllDataSourcesStarted() is called.
  // Imagine now that a 4th data source registers while the trace is ongoing.
  // This would hit the AllDataSourceInstancesStarted() condition again.
  // In this case, however, we don't want to re-notify the consumer again.
  // That would be unexpected (even if, perhaps, technically correct) and
  // trigger bugs in the consumer.
  if (did_notify_all_data_source_started_)
    return;

  PERFETTO_DLOG("All data sources started");

  // TODO
  // SnapshotLifecyleEvent(
  //     protos::pbzero::TracingServiceEvent::kAllDataSourcesStartedFieldNumber,
  //     true /* snapshot_clocks */);

  did_notify_all_data_source_started_ = true;
  consumer_.Send(M_Consumer_AllDataSourcesStarted());
}

void AsyncTracingSession::On(M_Session_Initialize) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncTracingSession::On(M_Session_Start) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncTracingSession::On(M_Session_Stop) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncTracingSession::On(M_Session_Flush) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncTracingSession::On(M_Session_ScrapeBuffers) {
  PERFETTO_FATAL("Not implemented");
}

}  // namespace perfetto
