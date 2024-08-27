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
#include "src/tracing/service/data_source_instance.h"
#include "src/tracing/service/trace_buffer.h"
#include "src/tracing/service/service_constants.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/perfetto/tracing_service_event.pbzero.h"

namespace perfetto {

AsyncTracingSession::AsyncTracingSession(
    std::shared_ptr<DataSourceInstanceID> ldsii,
    std::optional<WriteIntoFileParams>  wfp,
    std::unique_ptr<protozero::MessageFilter> tf,
    bool compress_deflate,
    std::vector<BufferID> buffers_index,
    std::map<BufferID, std::unique_ptr<TraceBuffer>> buffers)
    : id_(attrs().id),
      last_data_source_instance_id_(std::move(ldsii)),
      write_into_file_params_(std::move(wfp)),
      buffers_(std::move(buffers)),
      buffers_index_(std::move(buffers_index)),
      compress_deflate_(compress_deflate),
      snapshot_periodic_task_(task_runner()),
      timed_stop_task_(task_runner()),
      trace_filter_(std::move(tf)) {
  PERFETTO_DCHECK(id_ > 0);

  // Does anybody use write_into_file_?
  write_into_file_ = write_into_file_params_.has_value();
}

void AsyncTracingSession::On(M_Session_Configure msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  // Bla bla bla. do all the stuff and checks.

  if (write_into_file_params_.has_value()) {
    file_writer_ = AsyncTraceFileWriter::CreateNew(task_runner());
    // This sends us a M_FileWriter_Teminated when the writer stops, see
    // comments in On(M_FileWriter_Teminated) for details on when this happens.
    file_writer_.SendTerminationResultTo(GetHandleToSelf());
    file_writer_.Send(M_FileWriter_Initialize(std::move(*write_into_file_params_)));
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
  M_FileWriter_ReadBuffersData data_msg{};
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
  PERFETTO_DCHECK_THREAD(thread_checker_);

  bool disable_immediately = msg.disable_immediately;
  // MaybeLogUploadEvent(config_, tracing_session->trace_uuid,
  //                     PerfettoStatsdAtom::kTracedDisableTracing);

  // Note: any early return here will auto-reject the msg.done_promise by virtue
  // of RAII.

  switch (state_) {
    case State::DISABLED:
      // Nothing to do, it's disabled already. Likely the consumer sent a double
      // disable request (e.g., Ctrl-C soon after the natural timeout).
      PERFETTO_DCHECK(AllDataSourceInstancesStopped());
      return;

    case State::CLONED_READ_ONLY:
      PERFETTO_DLOG("DisableTracing() cannot be called on a cloned session");
      return;

    // This is either:
    // A) The case of a graceful DisableTracing() call followed by a call to
    //    FreeBuffers(), iff |disable_immediately| == true. In this case we want
    //    to accelerate the stopping sequence and avoid waiting for acks.
    //    See comments below for more details.
    // B) A spurious call, iff |disable_immediately| == false, in which case
    //    there is nothing to do.
    case State::DISABLING_WAITING_STOP_ACKS:
      PERFETTO_DCHECK(!AllDataSourceInstancesStopped());
      if (!disable_immediately)
        return;
      break;  // Continues below.

    case State::CONFIGURED:
      // If the session didn't even start there is no need to orchestrate a
      // graceful stop of data sources.
      disable_immediately = true;
      break;

    // This is the nominal case, continues below.
    case State::STARTED:
      break;
  }

  // There is an edge case here which warrants some extra comment. Imagine a
  // Disable(immediately=false) followed soon by a Disable(immediately=true).
  // In this case the following should happen:
  // - We already told the data sources to stop in the first Disable, so we are
  //   not going to tell them again. We still call dsi.Stop() on all instances
  //   (Because a new DS might have creeped in last minute, in a very
  //   unfortunate case), but we rely on dsi.Stop() to internally no-op due to
  //   its own state tracking.
  // - We want to avoid waiting for the original DS stop timeout. What is going
  //   to happen here is that the Stop(kStopImmediately) is going to cause the
  //   stop_ack previously returned by dsi.Stop(kWait) to be resolved. As a
  //   consequence both the current aggregated `done_promise` and the one
  //   previosly returned by Disable(immediately=false) will be resolved soon,
  //   without waiting for acks. In other words the second Disable() has side
  //   effects on the first once, accelerating it.

  state_ = State::DISABLING_WAITING_STOP_ACKS;

  const auto ds_stop_mode =
      disable_immediately
          ? DataSourceInstance::StopMode::kStopImmediately
          : DataSourceInstance::StopMode::kWaitForStopAckIfSupported;
  std::list<base::Future<void>> all_stop_acks;
  for (DataSourceInstance& dsi : data_source_instances_) {
    PERFETTO_DCHECK(dsi.state() == DataSourceInstance::State::CONFIGURED ||
                    dsi.state() == DataSourceInstance::State::STARTING ||
                    dsi.state() == DataSourceInstance::State::STARTED);
    all_stop_acks.emplace_back(dsi.Stop(ds_stop_mode));
  }


  // If the periodic task is running, we can stop the periodic snapshot timer
  // here instead of waiting until FreeBuffers to prevent useless snapshots
  // which won't be read.
  snapshot_periodic_task_.Reset();

  // Stop guarrantees that all Stop tasks will resolve eventually, due to the
  // data source stop timeout. If the set is empty, WaitAll will resolve
  // immediately (% a PostTask()).
  base::PromiseJoin(std::move(all_stop_acks))
      .Then([done_promise = std::move(msg.done_promise)](
                std::unique_ptr<std::list<bool>>) {
        // We don't care if the individual promises were resolved (stop acked)
        // or rejected (stop timed out or producer disconnected), which is why
        // we ignore the list<bool> here. We only care to wait for the point
        // when all data sources acked or timed out, and letting that know to
        // the caller.
        done_promise.Resolve();
      });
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

// This is called by TracingServiceImplV2 in two places:
// On(M_SvcPrd_UnregisterDataSource) when the producer explicitly unregisters.
// On(M_SvcPrd_Disconnected) when the producer disconnects.
// Here we want to find all the instances associated with the DS name (there
// can be more than one) and stop + remove them.
void AsyncTracingSession::RemoveAllDataSourceInstancesFor(const base::AsyncHandle<AsyncProducer>& producer, const std::string& ds_name) {
  bool removed = false;
  for (auto it = ds_instances_.begin(); it != ds_instances_.end();) {
    if (it->producer() == producer && it->attrs().ds_name == ds_name) {
      it->Stop(DataSourceInstance::StopMode::kStopImmediately);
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

void AsyncTracingSession::MaybeAddNewDataSourceToSession(
    const DataSourceDescriptor& desc,
    base::AsyncHandle<AsyncProducer> producer) {
  if (state_ != State::STARTED && state_ != State::CONFIGURED) {
    return;
  }

  TraceConfig::ProducerConfig producer_config;
  for (const auto& config : config_.producers()) {
    if (producer.attrs().name == config.producer_name()) {
      producer_config = config;
      break;
    }
  }
  for (const auto& cfg_data_source : config_.data_sources()) {
    if (cfg_data_source.config().name() != desc.name())
      continue;
    DataSourceInstance* ds_inst =
        SetupDataSource(cfg_data_source, producer_config, producer);
    if (ds_inst && state_ == State::STARTED)
      StartDataSourceInstance(ds_inst);
  }
}

DataSourceInstance* AsyncTracingSession::SetupDataSource(
    const TraceConfig::DataSource& cfg_data_source,
    const TraceConfig::ProducerConfig& producer_cfg,
    const DataSourceDescriptor& desc,
    base::AsyncHandle<AsyncProducer> producer) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (!NameMatchesFilter(producer.attrs().name,
                         cfg_data_source.producer_name_filter(),
                         cfg_data_source.producer_name_regex_filter())) {
    PERFETTO_DLOG("Data source: %s is filtered out for producer: %s",
                  cfg_data_source.config().name().c_str(),
                  producer.attrs().name.c_str());
    return nullptr;
  }

  auto relative_buffer_id = cfg_data_source.config().target_buffer();
  if (relative_buffer_id >= buffers_index_.size()) {
    PERFETTO_LOG(
        "The TraceConfig for DataSource %s specified a target_buffer out of "
        "bound (%d). Skipping it.",
        cfg_data_source.config().name().c_str(), relative_buffer_id);
    return nullptr;
  }

  // Create a copy of the DataSourceConfig specified in the trace config. This
  // will be passed to the producer after translating the |target_buffer| id.
  // The |target_buffer| parameter passed by the consumer in the trace config is
  // relative to the buffers declared in the same trace config. This has to be
  // translated to the global BufferID before passing it to the producers, which
  // don't know anything about tracing sessions and consumers.

  DataSourceConfig ds_config = cfg_data_source.config();  // Deliberate copy.
  ds_config.set_trace_duration_ms(config_.duration_ms());

  uint32_t stop_timeout_ms = config_.data_source_stop_timeout_ms();
  if (stop_timeout_ms == 0)
    stop_timeout_ms = svc_const::kDataSourceStopTimeoutMs;

  // Rationale for `if (prefer) set_prefer(true)`, rather than `set(prefer)`:
  // ComputeStartupConfigHash() in tracing_muxer_impl.cc compares hashes of the
  // DataSourceConfig and expects to know (and clear) the fields generated by
  // the tracing service. Unconditionally adding a new field breaks backward
  // compatibility of startup tracing with older SDKs, because the serialization
  // also propagates unkonwn fields, breaking the hash matching check.
  if (config_.prefer_suspend_clock_for_duration())
    ds_config.set_prefer_suspend_clock_for_duration(true);

  ds_config.set_stop_timeout_ms(stop_timeout_ms);
  ds_config.set_enable_extra_guardrails(config_.enable_extra_guardrails());
  if (IsInitiatorPrivileged()) {
    ds_config.set_session_initiator(
        DataSourceConfig::SESSION_INITIATOR_TRUSTED_SYSTEM);
  } else {
    // Unset in case the consumer set it.
    // We need to be able to trust this field.
    ds_config.set_session_initiator(
        DataSourceConfig::SESSION_INITIATOR_UNSPECIFIED);
  }
  ds_config.set_tracing_session_id(id_);
  BufferID global_id = buffers_index_[relative_buffer_id];
  PERFETTO_DCHECK(global_id);
  ds_config.set_target_buffer(global_id);

  bool notify_state_changes_to_consumer = TODO;
  DataSourceInstanceID inst_id = ++(*last_data_source_instance_id_);
  DataSourceInstance::Attrs ds_attrs{
      inst_id,
      desc.name(),
      producer.attrs().name,
      ds_config,
      desc.will_notify_on_start() ? svc_const::kDataSourceSartTimeoutMs : 0,
      desc.will_notify_on_stop() ? stop_timeout_ms : 0,
      desc.handles_incremental_state_clear(),
      desc.no_flush(),
      notify_state_changes_to_consumer};

  // The DSI ctor sends the OnDataSourceInstanceStateChange to the consumer and
  // M_Prd_SetupDataSource to the producer.
  // In this occasion, AsyncProducer::On(M_Prd_SetupDataSource msg) will also
  // setup the shared memory.
  ds_instances_.emplace_back(
      DataSourceInstance(std::move(ds_attrs), producer_cfg, task_runner(),
                         GetHandleToSelf(), std::move(producer), consumer_));
  return &ds_instances_.back();
}

void AsyncTracingSession::RemoveProducer(base::AsyncHandle<AsyncProducer> producer) {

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
  msg.reply.Resolve(std::move(session));  // TODO use uptr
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

bool AsyncTracingSession::AllDataSourceInstancesStopped() {
  return std::all_of(ds_instances_.begin(), ds_instances_.end(),
                     [](const DataSourceInstance& ds) {
                       return ds.state() == DataSourceInstance::State::STOPPED;
                     });
}

void AsyncTracingSession::MaybeNotifyAllDataSourcesStarted() {
  PERFETTO_FATAL("Not implemented");
}
}  // namespace perfetto
