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
#include "src/tracing/service/async_trace_file_writer.h"
#include "src/tracing/service/trace_buffer.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/perfetto/tracing_service_event.pbzero.h"

namespace perfetto {

void AsyncTracingSession::On(M_Session_Enable msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  const TraceConfig& cfg = *msg.trace_config;

  // Bla bla bla. do all the stuff and checks.

  if (cfg.write_into_file()) {
    file_writer_ = AsyncTraceFileWriter::CreateNew(task_runner());

    // This sends us a M_FileWriter_Teminated when the writer stops, see
    // comments in On(M_FileWriter_Teminated) for details on when this happens.
    file_writer_.SendTerminationResultTo(GetHandleToSelf());
    file_writer_.Send(M_FileWriter_Initialize(std::move(msg.trace_fd),
                                              cfg.max_file_size_bytes(),
                                              cfg.file_write_period_ms()));
  }
}

void AsyncTracingSession::On(M_Session_Start) {}

// This message is sent by AsyncConsumer when it wants to read back data.
// We send only up to kApproxBytesPerMsg bytes. It's the AsyncConsumer's
// reponsibility to request more data if has_more == true. This is to avoid
// flooding the PostMessage channel between AsyncTracingSession and
// AsyncConsumer, copying all the trace data in flight in memory in one go.
void AsyncTracingSession::On(M_Session_ReadIntoConsumer msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  bool reply_sent = false;
  auto esure_reply_on_scope_exit = base::OnScopeExit([&] {
    // In cases of early termination sends an empty message with EOF=true to
    // ensure we always terminate properly the Consumer IPC request.
    if (!reply_sent)
      msg.consumer.Send(M_Consumer_ReadBuffersData());
  });

  if (write_into_file_) {
    // If the consumer enabled tracing and asked to save the contents into the
    // passed file makes little sense to also try to read the buffers over IPC,
    // as that would just steal data from the periodic draining task.
    PERFETTO_ELOG("Consumer trying to read from write_into_file session.");
    return;
  }

  // if (IsWaitingForTrigger())
  //  return;

  // This is a rough threshold to determine how much to read from the buffer in
  // each task. This is to avoid executing a single huge sending task for too
  // long and risk to hit the watchdog. This is *not* an upper bound: we just
  // stop accumulating new packets and PostTask *after* we cross this threshold.
  // This constant essentially balances the PostTask and IPC overhead vs the
  // responsiveness of the service. An extremely small value will cause one IPC
  // and one PostTask for each slice but will keep the service extremely
  // responsive. An extremely large value will batch the send for the full
  // buffer in one large task, will hit the blocking send() once the socket
  // buffers are full and hang the service for a bit (until the consumer
  // catches up).
  static constexpr size_t kApproxBytesPerMsg = 32768;
  M_Consumer_ReadBuffersData data_msg{};
  data_msg.packets = ReadBuffers(kApproxBytesPerMsg, &data_msg.has_more);
  msg.consumer.Send(std::move(data_msg));
  reply_sent = true;
}

// This message is sent from AsyncTraceFileWriter in two occasions.
// In both cases the design here is such that AsyncTraceFileWriter "pulls" data
// from us, deciding the cadence.
// 1. Periodically every write_period_ms. See the logic in
//    AsyncTraceFileWriter::On(M_FileWriter_PeriodicTick).
// 2. From AsyncTraceFileWriter::On(M_FileWriter_ReadBuffersData) when
//    has_more == true, to pull more data without waiting for the next period
//    We do this, rather than queueing all messages upfront from here, to avoid
//    buffering the whole trace in memory in the PostMessage() queue. Some trace
//    config specify a file period of 24h which really means "do all the reading
//    when the trace stops".
void AsyncTracingSession::On(M_Session_ReadIntoFile) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  // if (IsWaitingForTrigger())
  //  return;

  static constexpr size_t kWriteIntoFileChunkSize = 1024 * 1024ul;
  M_Consumer_ReadBuffersData data_msg{};
  data_msg.packets = ReadBuffers(kWriteIntoFileChunkSize, &data_msg.has_more);

  // If has_more == true, AsyncTraceFileWriter will send immediately us another
  // M_Session_ReadIntoFile, re-kicking this after a PostMessage() roundtrip.
  file_writer_.Send(std::move(data_msg));
}

// This message is sent by AsyncTraceFileWriter when it terminates. This happens
// because: (1) we hit the max_file_size_bytes; (2) an I/O error happens; (3) we
// send it a M_FileWriter_Stop message (e.g. when the consumer asks us to stop
// the session) and ask it to stop and close the file.
// In any case, at this point we are guarranteed that the file descriptor is
// flushed and closed.
void AsyncTracingSession::On(M_FileWriter_Teminated msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_DLOG("Trace closed, wrote %" PRIu64 " bytes", msg.bytes_written);
  // TODO what else to do here?
}

void AsyncTracingSession::On(M_Session_Disable msg) {


}

std::vector<TracePacket> AsyncTracingSession::ReadBuffers(size_t threshold,
                                                          bool* has_more) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  *has_more = false;
  base::ignore_result(threshold);
  // TODO copy over all ReadBuffers.
  return std::vector<TracePacket>();
}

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
void AsyncTracingSession::On(M_Session_Flush) {
  PERFETTO_FATAL("Not implemented");
}
void AsyncTracingSession::On(M_Session_ScrapeBuffers) {
  PERFETTO_FATAL("Not implemented");
}

}  // namespace perfetto
