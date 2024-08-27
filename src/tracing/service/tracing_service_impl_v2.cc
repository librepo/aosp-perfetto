/*
 * Copyright (C) 2017 The Android Open Source Project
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

#include "src/tracing/service/tracing_service_impl_v2.h"

#include <unordered_set>

#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/version.h"
#include "src/android_stats/statsd_logging_helper.h"
#include "src/protozero/filtering/message_filter.h"
#include "src/protozero/filtering/string_filter.h"
#include "src/tracing/service/async_consumer.h"
#include "src/tracing/service/async_producer.h"
#include "src/tracing/service/async_tracing_session.h"
#include "src/tracing/service/trace_buffer.h"

#include "protos/perfetto/common/tracing_service_state.gen.h"
#include "protos/perfetto/config/trace_config.gen.h"
#include "src/android_stats/perfetto_atoms.h"

// TODO handle destruction of AsyncTracingSession.

namespace perfetto {

// TODO: i'm fwd declaring these boring functions to make the WIP cl easier to
// read by pushing them at the end. Not planning to do this in final code.
namespace {
std::tuple<size_t, size_t> EnsureValidShmSizes(size_t, size_t);
bool IsCloneAllowed(uid_t cloner_uid, uid_t session_uid, int bugreport_score);
bool ShouldLogEvent(const TraceConfig&);
using TraceFilter = protos::gen::TraceConfig::TraceFilter;
std::optional<protozero::StringFilter::Policy> ConvertPolicy(
    TraceFilter::StringFilterPolicy);
}  // namespace

TracingServiceImplV2::TracingServiceImplV2(
    std::unique_ptr<SharedMemory::Factory> shm_factory,
    base::TaskRunner* task_runner,
    InitOpts init_opts)
    : task_runner_(task_runner),
      init_opts_(std::move(init_opts)),
      last_data_source_instance_id_(new DataSourceInstanceID(0)),
      shm_factory_(std::move(shm_factory)) {}

TracingServiceImplV2::~TracingServiceImplV2() = default;

std::unique_ptr<TracingService::ProducerEndpoint>
TracingServiceImplV2::ConnectProducer(
    Producer* producer,
    const ClientIdentity& client_identity,
    const std::string& producer_name,
    size_t shared_memory_size_hint_bytes,
    bool in_process,
    ProducerSMBScrapingMode smb_scraping_mode,
    size_t shared_memory_page_size_hint_bytes,
    std::unique_ptr<SharedMemory> producer_provided_shm,
    const std::string& sdk_version) {
  base::ignore_result(shared_memory_size_hint_bytes);
  base::ignore_result(shared_memory_page_size_hint_bytes);

  // TODO uncomment this, didn't port lockdown_mode yet.
  // auto uid = client_identity.uid();
  // if (lockdown_mode_ && uid != base::GetCurrentUserId()) {
  //   PERFETTO_DLOG("Lockdown mode. Rejecting producer with UID %ld",
  //                 static_cast<unsigned long>(uid));
  //   return nullptr;
  // }

  if (producers_.size() >= kMaxProducerID) {
    PERFETTO_DFATAL("Too many producers.");
    return nullptr;
  }

  // TODO. Note for daniele: So we need an ID because TraceBuffer uses it to key
  // chunks internally. Other than this use case, we don't use the ProducerID
  // anywhere else and we just use the AsyncHandle<Producer> elsewhere.
  // In fact it seems we don't even need AsyncProducer to know its own ID for
  // anything other than logging. we can keep the lookup map from handle > id
  // local to us here.
  const ProducerID id =
      ProducerID(++last_producer_id_);  // TODO DNS GetNextProducerID();
  bool smb_scraping_enabled = false;    // TODO smb_scraping_enabled_;
  switch (smb_scraping_mode) {
    case ProducerSMBScrapingMode::kDefault:
      break;
    case ProducerSMBScrapingMode::kEnabled:
      smb_scraping_enabled = true;
      break;
    case ProducerSMBScrapingMode::kDisabled:
      smb_scraping_enabled = false;
      break;
  }

  size_t page_size = 0;
  if (producer_provided_shm) {
    // The producer supplied an SMB. This is used only by Chrome; in the most
    // common cases the SMB is created by the service and passed via
    // OnTracingSetup(). Verify that it is correctly sized before we attempt to
    // use it. The transport layer has to verify the integrity of the SMB (e.g.
    // ensure that the producer can't resize if after the fact).
    size_t shm_size;
    std::tie(shm_size, page_size) = EnsureValidShmSizes(
        producer_provided_shm->size(), shared_memory_page_size_hint_bytes);
    if (shm_size == producer_provided_shm->size() &&
        page_size == shared_memory_size_hint_bytes) {
      PERFETTO_DLOG(
          "Adopting producer-provided SMB of %zu kB for producer \"%s\"",
          shm_size / 1024, producer_name.c_str());
      // endpoint->SetupSharedMemory(std::move(shm), page_size,
      //                             /*provided_by_producer=*/true);
    } else {
      PERFETTO_LOG(
          "Discarding incorrectly sized producer-provided SMB for producer "
          "\"%s\", falling back to service-provided SMB. Requested sizes: %zu "
          "B total, %zu B page size; suggested corrected sizes: %zu B total, "
          "%zu B page size",
          producer_name.c_str(), producer_provided_shm->size(),
          shared_memory_page_size_hint_bytes, shm_size, page_size);
      producer_provided_shm.reset();
    }
  }  // if (producer_provided_shm)

  auto attrs = std::make_shared<AsyncProducerAttrs>(id, client_identity,
                                                    producer_name, sdk_version);
  std::unique_ptr<AsyncProducer> endpoint(
      new AsyncProducer(GetHandleToSelf(), producer, in_process,
                        smb_scraping_enabled, shm_factory_));

  // The lifecycle of the AsyncProducer is owned by the IPC layer, which gets
  // the unique_ptr that we return here. For this reason we use AttachToExisting
  // rather than CreateNew.
  base::AsyncHandle<AsyncProducer> handle = AsyncProducer::AttachToExisting(
      task_runner_, endpoint.get(), std::move(attrs));

  // This will cause a M_SvcPrd_Disconnected to be sent to us when the
  // AsyncProducer hits its dtor, which then calls Terminate(disconnected_msg).
  handle.SendTerminationResultTo(GetHandleToSelf());

  handle.Send(M_Prd_OnConnect());

  if (producer_provided_shm) {
    handle.Send(M_Prd_SetupProducerProvidedShm(std::move(producer_provided_shm),
                                               page_size));
  }

  auto it_and_inserted = producers_.insert({std::move(handle), id});
  PERFETTO_CHECK(it_and_inserted.second);

  return endpoint;
}

// This is a macro because we want the call-site line number for the ELOG.
#define PERFETTO_SVC_ERR(...)                \
  (void)(([&] {                              \
    PERFETTO_ELOG(__VA_ARGS__);              \
    base::StackString<255> err(__VA_ARGS__); \
    on_error(err.ToStdString());             \
  })())

void TracingServiceImplV2::On(M_SvcCns_CreateTracingSession msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  const uid_t consumer_uid = msg.consumer.attrs().uid();

  auto on_error = [&msg](std::string err) {
    msg.consumer.Send(M_Consumer_TracingSessionCreated(
        base::AsyncHandle<AsyncTracingSession>(), std::move(err)));
  };

  const TraceConfig& cfg = msg.trace_cfg;

  // If the producer is specifying a UUID, respect that (at least for the first
  // snapshot). Otherwise generate a new UUID.
  base::Uuid uuid(cfg.trace_uuid_lsb(), cfg.trace_uuid_msb());
  if (!uuid)
    uuid = base::Uuidv4();

  // TODO have some nice consuemr ID for logging purposes?
  PERFETTO_DLOG("Enabling tracing, UUID: %s", uuid.ToPrettyString().c_str());

  MaybeLogUploadEvent(cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracing);

  const uint32_t max_duration_ms =
      cfg.enable_extra_guardrails()
          ? svc_const::kGuardrailsMaxTracingDurationMillis
          : svc_const::kMaxTracingDurationMillis;
  if (cfg.duration_ms() > max_duration_ms) {
    MaybeLogUploadEvent(cfg, uuid,
                        PerfettoStatsdAtom::kTracedEnableTracingTooLongTrace);
    return PERFETTO_SVC_ERR("Requested too long trace (%" PRIu32
                            "ms  > %" PRIu32 " ms)",
                            cfg.duration_ms(), max_duration_ms);
  }

  const bool has_trigger_config =
      GetTriggerMode(cfg) != TraceConfig::TriggerConfig::UNSPECIFIED;
  if (has_trigger_config &&
      (cfg.trigger_config().trigger_timeout_ms() == 0 ||
       cfg.trigger_config().trigger_timeout_ms() > max_duration_ms)) {
    MaybeLogUploadEvent(
        cfg, uuid,
        PerfettoStatsdAtom::kTracedEnableTracingInvalidTriggerTimeout);
    return PERFETTO_SVC_ERR(
        "Traces with START_TRACING triggers must provide a positive "
        "trigger_timeout_ms < 7 days (received %" PRIu32 "ms)",
        cfg.trigger_config().trigger_timeout_ms());
  }

  // This check has been introduced in May 2023 after finding b/274931668.
  if (static_cast<int>(cfg.trigger_config().trigger_mode()) >
      TraceConfig::TriggerConfig::TriggerMode_MAX) {
    MaybeLogUploadEvent(
        cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingInvalidTriggerMode);
    return PERFETTO_SVC_ERR(
        "The trace config specified an invalid trigger_mode");
  }

  if (cfg.trigger_config().use_clone_snapshot_if_available() &&
      cfg.trigger_config().trigger_mode() !=
          TraceConfig::TriggerConfig::STOP_TRACING) {
    MaybeLogUploadEvent(
        cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingInvalidTriggerMode);
    return PERFETTO_SVC_ERR(
        "trigger_mode must be STOP_TRACING when "
        "use_clone_snapshot_if_available=true");
  }

  if (has_trigger_config && cfg.duration_ms() != 0) {
    MaybeLogUploadEvent(
        cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingDurationWithTrigger);
    return PERFETTO_SVC_ERR(
        "duration_ms was set, this must not be set for traces with triggers.");
  }

  for (char c : cfg.bugreport_filename()) {
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) {
      MaybeLogUploadEvent(
          cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingInvalidBrFilename);
      return PERFETTO_SVC_ERR(
          "bugreport_filename contains invalid chars. Use [a-zA-Z0-9-_.]+");
    }
  }

  if ((GetTriggerMode(cfg) == TraceConfig::TriggerConfig::STOP_TRACING ||
       GetTriggerMode(cfg) == TraceConfig::TriggerConfig::CLONE_SNAPSHOT) &&
      cfg.write_into_file()) {
    // We don't support this usecase because there are subtle assumptions which
    // break around TracingServiceEvents and windowed sorting (i.e. if we don't
    // drain the events in ReadBuffersIntoFile because we are waiting for
    // STOP_TRACING, we can end up queueing up a lot of TracingServiceEvents and
    // emitting them wildy out of order breaking windowed sorting in trace
    // processor).
    MaybeLogUploadEvent(
        cfg, uuid,
        PerfettoStatsdAtom::kTracedEnableTracingStopTracingWriteIntoFile);
    return PERFETTO_SVC_ERR(
        "Specifying trigger mode STOP_TRACING/CLONE_SNAPSHOT and "
        "write_into_file together is unsupported");
  }

  std::unordered_set<std::string> triggers;
  for (const auto& trigger : cfg.trigger_config().triggers()) {
    if (!triggers.insert(trigger.name()).second) {
      MaybeLogUploadEvent(
          cfg, uuid,
          PerfettoStatsdAtom::kTracedEnableTracingDuplicateTriggerName);
      return PERFETTO_SVC_ERR("Duplicate trigger name: %s",
                              trigger.name().c_str());
    }
  }

  if (cfg.enable_extra_guardrails()) {
    if (cfg.deferred_start()) {
      MaybeLogUploadEvent(
          cfg, uuid,
          PerfettoStatsdAtom::kTracedEnableTracingInvalidDeferredStart);
      return PERFETTO_SVC_ERR(
          "deferred_start=true is not supported in unsupervised traces");
    }
    uint64_t buf_size_sum = 0;
    for (const auto& buf : cfg.buffers()) {
      if (buf.size_kb() % 4 != 0) {
        MaybeLogUploadEvent(
            cfg, uuid,
            PerfettoStatsdAtom::kTracedEnableTracingInvalidBufferSize);
        return PERFETTO_SVC_ERR(
            "buffers.size_kb must be a multiple of 4, got %" PRIu32,
            buf.size_kb());
      }
      buf_size_sum += buf.size_kb();
    }

    uint32_t max_tracing_buffer_size_kb =
        std::max(svc_const::kGuardrailsMaxTracingBufferSizeKb,
                 cfg.guardrail_overrides().max_tracing_buffer_size_kb());
    if (buf_size_sum > max_tracing_buffer_size_kb) {
      MaybeLogUploadEvent(
          cfg, uuid,
          PerfettoStatsdAtom::kTracedEnableTracingBufferSizeTooLarge);
      return PERFETTO_SVC_ERR("Requested too large trace buffer (%" PRIu64
                              "kB  > %" PRIu32 " kB)",
                              buf_size_sum, max_tracing_buffer_size_kb);
    }
  }

  if (cfg.buffers_size() > svc_const::kMaxBuffersPerConsumer) {
    MaybeLogUploadEvent(cfg, uuid,
                        PerfettoStatsdAtom::kTracedEnableTracingTooManyBuffers);
    return PERFETTO_SVC_ERR("Too many buffers configured (%d)",
                            cfg.buffers_size());
  }
  // Check that the config specifies all buffers for its data sources. This
  // is also checked in SetupDataSource, but it is simpler to return a proper
  // error to the consumer from here (and there will be less state to undo).
  for (const TraceConfig::DataSource& cfg_data_source : cfg.data_sources()) {
    size_t num_buffers = static_cast<size_t>(cfg.buffers_size());
    size_t target_buffer = cfg_data_source.config().target_buffer();
    if (target_buffer >= num_buffers) {
      MaybeLogUploadEvent(
          cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingOobTargetBuffer);
      return PERFETTO_SVC_ERR(
          "Data source \"%s\" specified an out of bounds target_buffer (%zu >= "
          "%zu)",
          cfg_data_source.config().name().c_str(), target_buffer, num_buffers);
    }
  }

  if (!cfg.unique_session_name().empty()) {
    const std::string& name = cfg.unique_session_name();
    for (auto& s : sessions_) {
      if (s.state() == AsyncTracingSession::State::CLONED_READ_ONLY)
        continue;  // Don't consider cloned sessions in uniqueness checks.
      if (s.config().unique_session_name() == name) {
        MaybeLogUploadEvent(
            cfg, uuid,
            PerfettoStatsdAtom::kTracedEnableTracingDuplicateSessionName);
        std::string err = "A trace with this unique session name (" + name +
                          ") already exists";
        // This happens frequently, don't make it an "E"LOG.
        PERFETTO_LOG("%s", err.c_str());
        on_error(err);
        return;
      }
    }
  }

  if (!cfg.session_semaphores().empty()) {
    struct SemaphoreSessionsState {
      uint64_t smallest_max_other_session_count =
          std::numeric_limits<uint64_t>::max();
      uint64_t session_count = 0;
    };
    // For each semaphore, compute the number of active sessions and the
    // MIN(limit).
    std::unordered_map<std::string, SemaphoreSessionsState>
        sem_to_sessions_state;
    for (const auto& s : sessions_) {
      if (s.state() == AsyncTracingSession::State::CLONED_READ_ONLY ||
          s.state() == AsyncTracingSession::State::DISABLED) {
        // Don't consider cloned or disabled sessions in checks.
        continue;
      }
      for (const auto& sem : s.config().session_semaphores()) {
        auto& sessions_state = sem_to_sessions_state[sem.name()];
        sessions_state.smallest_max_other_session_count =
            std::min(sessions_state.smallest_max_other_session_count,
                     sem.max_other_session_count());
        sessions_state.session_count++;
      }
    }

    // Check if any of the semaphores declared by the config clashes with any of
    // the currently active semaphores.
    for (const auto& semaphore : cfg.session_semaphores()) {
      auto it = sem_to_sessions_state.find(semaphore.name());
      if (it == sem_to_sessions_state.end()) {
        continue;
      }
      uint64_t max_other_session_count =
          std::min(semaphore.max_other_session_count(),
                   it->second.smallest_max_other_session_count);
      if (it->second.session_count > max_other_session_count) {
        MaybeLogUploadEvent(
            cfg, uuid,
            PerfettoStatsdAtom::
                kTracedEnableTracingFailedSessionSemaphoreCheck);
        return PERFETTO_SVC_ERR(
            "Semaphore \"%s\" exceeds maximum allowed other session count "
            "(%" PRIu64 " > min(%" PRIu64 ", %" PRIu64 "))",
            semaphore.name().c_str(), it->second.session_count,
            semaphore.max_other_session_count(),
            it->second.smallest_max_other_session_count);
      }
    }
  }

  if (cfg.enable_extra_guardrails()) {
    // unique_session_name can be empty
    const std::string& name = cfg.unique_session_name();
    int64_t now_s = base::GetBootTimeS().count();

    // Remove any entries where the time limit has passed so this map doesn't
    // grow indefinitely:
    std::map<std::string, int64_t>& sessions = session_to_last_trace_s_;
    for (auto it = sessions.cbegin(); it != sessions.cend();) {
      if (now_s - it->second > svc_const::kMinSecondsBetweenTracesGuardrail) {
        it = sessions.erase(it);
      } else {
        ++it;
      }
    }

    int64_t& previous_s = session_to_last_trace_s_[name];
    if (previous_s == 0) {
      previous_s = now_s;
    } else {
      MaybeLogUploadEvent(
          cfg, uuid,
          PerfettoStatsdAtom::kTracedEnableTracingSessionNameTooRecent);
      return PERFETTO_SVC_ERR(
          "A trace with unique session name \"%s\" began less than %" PRId64
          "s ago (%" PRId64 "s)",
          name.c_str(), svc_const::kMinSecondsBetweenTracesGuardrail,
          now_s - previous_s);
    }
  }

  const int sessions_for_uid = static_cast<int>(
      std::count_if(sessions_.begin(), sessions_.end(),
                    [consumer_uid](const AsyncTracingSession& s) {
                      return s.consumer_uid() == consumer_uid;
                    }));

  int per_uid_limit = svc_const::kMaxConcurrentTracingSessionsPerUid;
  if (consumer_uid == 1066 /* AID_STATSD*/) {
    per_uid_limit = svc_const::kMaxConcurrentTracingSessionsForStatsdUid;
  }
  if (sessions_for_uid >= per_uid_limit) {
    MaybeLogUploadEvent(
        cfg, uuid,
        PerfettoStatsdAtom::kTracedEnableTracingTooManySessionsForUid);
    return PERFETTO_SVC_ERR(
        "Too many concurrent tracing sesions (%d) for uid %d limit is %d",
        sessions_for_uid, static_cast<int>(consumer_uid), per_uid_limit);
  }

  // TODO(primiano): This is a workaround to prevent that a producer gets stuck
  // in a state where it stalls by design by having more TraceWriterImpl
  // instances than free pages in the buffer. This is really a bug in
  // trace_probes and the way it handles stalls in the shmem buffer.
  if (sessions_.size() >= svc_const::kMaxConcurrentTracingSessions) {
    MaybeLogUploadEvent(
        cfg, uuid,
        PerfettoStatsdAtom::kTracedEnableTracingTooManyConcurrentSessions);
    return PERFETTO_SVC_ERR("Too many concurrent tracing sesions (%zu)",
                            sessions_.size());
  }

  // If the trace config provides a filter bytecode, setup the filter now.
  // If the filter loading fails, abort the tracing session rather than running
  // unfiltered.
  std::unique_ptr<protozero::MessageFilter> trace_filter;
  if (cfg.has_trace_filter()) {
    const auto& filt = cfg.trace_filter();
    trace_filter.reset(new protozero::MessageFilter());

    protozero::StringFilter& string_filter = trace_filter->string_filter();
    for (const auto& rule : filt.string_filter_chain().rules()) {
      auto opt_policy = ConvertPolicy(rule.policy());
      if (!opt_policy.has_value()) {
        MaybeLogUploadEvent(
            cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingInvalidFilter);
        return PERFETTO_SVC_ERR(
            "Trace filter has invalid string filtering rules, aborting");
      }
      string_filter.AddRule(*opt_policy, rule.regex_pattern(),
                            rule.atrace_payload_starts_with());
    }

    const std::string& bytecode_v1 = filt.bytecode();
    const std::string& bytecode_v2 = filt.bytecode_v2();
    const std::string& bytecode =
        bytecode_v2.empty() ? bytecode_v1 : bytecode_v2;
    if (!trace_filter->LoadFilterBytecode(bytecode.data(), bytecode.size())) {
      MaybeLogUploadEvent(
          cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingInvalidFilter);
      return PERFETTO_SVC_ERR("Trace filter bytecode invalid, aborting");
    }

    // The filter is created using perfetto.protos.Trace as root message
    // (because that makes it possible to play around with the `proto_filter`
    // tool on actual traces). Here in the service, however, we deal with
    // perfetto.protos.TracePacket(s), which are one level down (Trace.packet).
    // The IPC client (or the write_into_filte logic in here) are responsible
    // for pre-pending the packet preamble (See GetProtoPreamble() calls), but
    // the preamble is not there at ReadBuffer time. Hence we change the root of
    // the filtering to start at the Trace.packet level.
    if (!trace_filter->SetFilterRoot({TracePacket::kPacketFieldNumber})) {
      MaybeLogUploadEvent(
          cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingInvalidFilter);
      return PERFETTO_SVC_ERR("Failed to set filter root.");
    }
  }

  std::optional<WriteIntoFileParams> write_into_file_params;
  if (cfg.write_into_file()) {
    base::ScopedFile fd = std::move(msg.write_into_file_fd);
    if (!fd ^ !cfg.output_path().empty()) {
      MaybeLogUploadEvent(
          cfg, uuid,
          PerfettoStatsdAtom::kTracedEnableTracingInvalidFdOutputFile);
      return PERFETTO_SVC_ERR(
          "When write_into_file==true either a FD needs to be passed or "
          "output_path must be populated (but not both)");
    }
    if (!cfg.output_path().empty()) {
      fd = CreateTraceFile(cfg.output_path(), /*overwrite=*/false);
      if (!fd) {
        MaybeLogUploadEvent(
            cfg, uuid,
            PerfettoStatsdAtom::kTracedEnableTracingFailedToCreateFile);
        return PERFETTO_SVC_ERR("Failed to create the trace file %s",
                                cfg.output_path().c_str());
      }
    }
    write_into_file_params.emplace();
    write_into_file_params->trace_file = std::move(fd);
    uint32_t write_period_ms = cfg.file_write_period_ms();
    if (write_period_ms == 0)
      write_period_ms = svc_const::kDefaultWriteIntoFilePeriodMs;
    if (write_period_ms < min_write_period_ms_)
      write_period_ms = min_write_period_ms_;
    write_into_file_params->write_period_ms = write_period_ms;
    write_into_file_params->max_file_size_bytes = cfg.max_file_size_bytes();
    // tracing_session->bytes_written_into_file = 0;
  }

  bool compress_deflate = false;
  if (cfg.compression_type() == TraceConfig::COMPRESSION_TYPE_DEFLATE) {
    if (init_opts_.compressor_fn) {
      compress_deflate = true;
    } else {
      PERFETTO_LOG(
          "COMPRESSION_TYPE_DEFLATE is not supported in the current build "
          "configuration. Skipping compression");
    }
  }

  // Initialize the log buffers.
  bool did_allocate_all_buffers = true;
  bool invalid_buffer_config = false;

  // Allocate the trace buffers. Also create a map to translate a consumer
  // relative index (TraceConfig.DataSourceConfig.target_buffer) into the
  // corresponding BufferID, which is a global ID namespace for the service and
  // all producers.
  size_t total_buf_size_kb = 0;
  std::vector<BufferID> buffers_index;
  std::map<BufferID, std::unique_ptr<TraceBuffer>> buffers;
  const size_t num_buffers = static_cast<size_t>(cfg.buffers_size());
  buffers_index.reserve(num_buffers);
  for (size_t i = 0; i < num_buffers; i++) {
    const TraceConfig::BufferConfig& buffer_cfg = cfg.buffers()[i];
    BufferID global_id = buffer_ids_.Allocate();
    if (!global_id) {
      did_allocate_all_buffers = false;  // We ran out of IDs.
      break;
    }
    buffers_index.push_back(global_id);
    // TraceBuffer size is limited to 32-bit.
    const uint32_t buf_size_kb = buffer_cfg.size_kb();
    const uint64_t buf_size_bytes = buf_size_kb * static_cast<uint64_t>(1024);
    const size_t buf_size = static_cast<size_t>(buf_size_bytes);
    if (buf_size_bytes == 0 ||
        buf_size_bytes > std::numeric_limits<uint32_t>::max() ||
        buf_size != buf_size_bytes) {
      invalid_buffer_config = true;
      did_allocate_all_buffers = false;
      break;
    }
    total_buf_size_kb += buf_size_kb;
    TraceBuffer::OverwritePolicy policy =
        buffer_cfg.fill_policy() == TraceConfig::BufferConfig::DISCARD
            ? TraceBuffer::kDiscard
            : TraceBuffer::kOverwrite;
    auto it_and_inserted =
        buffers.emplace(global_id, TraceBuffer::Create(buf_size, policy));
    PERFETTO_DCHECK(it_and_inserted.second);  // buffers_.count(global_id) == 0.
    std::unique_ptr<TraceBuffer>& trace_buffer = it_and_inserted.first->second;
    if (!trace_buffer) {
      did_allocate_all_buffers = false;
      break;
    }
  }

  // This can happen if either:
  // - All the kMaxTraceBufferID slots are taken.
  // - OOM, or, more realistically, we exhausted virtual memory.
  // - The buffer size in the config is invalid.
  // In any case, free all the previously allocated buffers and abort.
  if (!did_allocate_all_buffers) {
    buffers.clear();
    for (BufferID global_id : buffers_index) {
      buffer_ids_.Free(global_id);
    }
    MaybeLogUploadEvent(cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracingOom);
    if (invalid_buffer_config) {
      return PERFETTO_SVC_ERR(
          "Failed to allocate tracing buffers: Invalid buffer sizes");
    }
    return PERFETTO_SVC_ERR(
        "Failed to allocate tracing buffers: OOM or too many buffers");
  }

  const TracingSessionID tsid = ++last_tracing_session_id_;

  auto ro_attrs =
      std::make_shared<AsyncTracingSessionAttrs>(tsid, uuid, msg.trace_cfg);
  sessions_.emplace_back(AsyncTracingSession(
      last_data_source_instance_id_, std::move(write_into_file_params),
      std::move(trace_filter), compress_deflate, std::move(buffers_index),
      std::move(buffers)));
  AsyncTracingSession* session = &sessions_.back();
  base::AsyncHandle<AsyncTracingSession> session_handle =
      AsyncTracingSession::AttachToExisting(task_runner(), session, ro_attrs);

  session_handle.Send(M_Session_Configure());
  msg.consumer.Send(M_Consumer_TracingSessionCreated(session_handle, ""));


TODO rimasto qui

  // Setup the data sources on the producers without starting them.
  for (const TraceConfig::DataSource& cfg_data_source : config_.data_sources()) {
    // Scan all the registered data sources with a matching name.
    auto range = data_sources_.equal_range(cfg_data_source.config().name());
    for (auto it = range.first; it != range.second; it++) {
      TraceConfig::ProducerConfig producer_config;
      for (const auto& config : cfg.producers()) {
        if (GetProducer(it->second.producer_id)->name_ ==
            config.producer_name()) {
          producer_config = config;
          break;
        }
      }
      SetupDataSource(cfg_data_source, producer_config, it->second,
                      tracing_session);
    }
  }

}

// This message is sent by AsyncProducer when its destroyed. The dtor is
// triggered by the IPC system, which owns the unique_ptr<> to it, which
// destroys it when a disconnection is detected.
// The AsyncProducer does a scraping pass on its dtor, queueing a final set of
// M_SvcPrd_CopyProducerPageIntoLogBuffer messages. there is no need to deal
// with scraping here.
void TracingServiceImplV2::On(M_SvcPrd_Disconnected msg) {
  base::AsyncHandle<AsyncProducer>& producer = msg.producer;
  auto it = producers_.find(producer);
  PERFETTO_CHECK(it != producers_.end());
  const ProducerID id = it->second;
  PERFETTO_DLOG("Producer %" PRIu16 " disconnected", id);

  for (auto it = data_sources_.begin(); it != data_sources_.end();) {
    auto next = it;
    next++;
    if (it->second.producer == producer)
      UnregisterDataSource(producer, it->second.descriptor.name());
    it = next;
  }

  producers_.erase(producer);

  // TODO fix this later.
  // UpdateMemoryGuardrail();
}

// This function does two things:
// - Does security checks (i.e. checks the producer is allowed into that buf).
// - Routes the request to the TracingSession, which is the one that actually
//   owns the TraceBuffer(s).
void TracingServiceImplV2::On(M_SvcPrd_CopyProducerPageIntoLogBuffer msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // if (!producer) {
  //   PERFETTO_DFATAL("Producer not found.");
  //   chunks_discarded_++;
  //   return;
  // }

  // TODO this requires a little bit of shenanigans which i'm not going to do
  // right now for laziness, as they are boring. Essentially here we have 1
  // msg that contains N commits, each with a buffer id. Each commit could
  // refer to the same TracingSessions, or to T <= N TracingSessions. So here
  // we need to take the one `msg` and split it into T messages, each
  // containing the commit object for the buffer it owns, and do a Send() to
  // each.

  // Something like:
  std::map<base::AsyncHandle<AsyncTracingSession>,
           M_SvcPrd_CopyProducerPageIntoLogBuffer>
      dst_msgs;
  for (auto& commit : msg.commits) {
    base::ignore_result(commit);
    // auto session_handle = FindSessionForBuffer(commit->buffer_id);
    // dst_msgs[session_handle].commits.push_back(std::move(commit));
  }

  for (auto& [session, commit] : dst_msgs) {
    // This one will do the actually buf.CopyChunkUntrusted.
    base::ignore_result(session);
    base::ignore_result(commit);
    // session.Send(std::move(commit));
  }

  // Verify that the producer is actually allowed to write into the target
  // buffer specified in the request. This prevents a malicious producer from
  // injecting data into a log buffer that belongs to a tracing session the
  // producer is not part of.
  // TODO this should be moved upstream into AsyncProducer, by communicating
  // upon M_Prd_SetupDataSource, which buffers it's allowed to write into.
  // if (!producer->is_allowed_target_buffer(buffer_id)) {
  //   PERFETTO_ELOG("Producer %" PRIu16
  //                 " tried to write into forbidden target buffer %" PRIu16,
  //                 producer_id_trusted, buffer_id);
  //   PERFETTO_DFATAL("Forbidden target buffer");
  //   chunks_discarded_++;
  //   return;
  // }

  // Same this below
  // If the writer was registered by the producer, it should only write into
  // the buffer it was registered with. std::optional<BufferID>
  // associated_buffer =
  //     producer->buffer_id_for_writer(writer_id);
  // if (associated_buffer && *associated_buffer != buffer_id) {
  //   PERFETTO_ELOG("Writer %" PRIu16 " of producer %" PRIu16
  //                 " was registered to write into target buffer %" PRIu16
  //                 ", but tried to write into buffer %" PRIu16,
  //                 writer_id, producer_id_trusted, *associated_buffer,
  //                 buffer_id);
  //   PERFETTO_DFATAL("Wrong target buffer");
  //   chunks_discarded_++;
  //   return;
  // }
}

void TracingServiceImplV2::UnregisterDataSource(
    const base::AsyncHandle<AsyncProducer>& producer,
    const std::string& ds_name) {
  for (AsyncTracingSession& s : sessions_) {
    // Tell the session to stop all the data source instances that match
    // the given name for the given producer.
    // AsyncTracingSession will handle the lifecycle of START/STOP-ing data
    // source instances for the producer.
    s.RemoveAllDataSourceInstancesFor(producer, ds_name);
  }

  for (auto it = data_sources_.begin(); it != data_sources_.end(); ++it) {
    if (it->second.producer == producer &&
        it->second.descriptor.name() == ds_name) {
      data_sources_.erase(it);
      return;
    }
  }
}

void TracingServiceImplV2::On(M_SvcCns_QueryServiceState msg) {
  const auto& args = msg.args;
  auto svc_state = std::make_shared<TracingServiceState>();

  svc_state->set_tracing_service_version(base::GetVersionString());

  for (const auto& kv : data_sources_) {
    if (args.sessions_only)
      break;
    const auto& registered_data_source = kv.second;
    auto* data_source = svc_state->add_data_sources();
    *data_source->mutable_ds_descriptor() = registered_data_source.descriptor;
    // TODO producer ID via readonly.
    // data_source->set_producer_id(static_cast<int>(registered_data_source.producer_id));
  }

  for (auto& p : producers_) {
    // base::ignore_result(p);
    PERFETTO_DLOG("Producer id: %d", p.first.attrs().id);
  }

  std::list<base::Future<TracingServiceState::TracingSession>> futures;
  for (auto& s : sessions_) {
    M_Session_QueryState msg;
    futures.emplace_back(msg.reply.GetFuture());
    s.session.Send(std::move(msg));
  }

  base::PromiseJoin(std::move(futures))
      .Then([svc_state, msg = std::move(msg)](
                std::unique_ptr<std::list<std::unique_ptr<
                    TracingServiceState::TracingSession>>> sessions) {
        int num_sessions = 0;
        int num_started = 0;
        for (std::unique_ptr<TracingServiceState::TracingSession>& s :
             *sessions) {
          if (!s)
            continue;
          if (!IsCloneAllowed(msg.req_uid, s->consumer_uid(),
                              s->bugreport_score())) {
            continue;
          }
          ++num_sessions;
          num_started += s->is_started() ? 1 : 0;
          *svc_state->add_tracing_sessions() = *s;
        }
        svc_state->set_num_sessions(num_sessions);
        svc_state->set_num_sessions_started(num_started);
        svc_state->set_supports_tracing_sessions(true);
        msg.result_promise.Resolve(std::move(*svc_state));
      });
}

// Boring stuff below
// -----------------------------------------------------------------------------

std::unique_ptr<TracingService::ConsumerEndpoint>
TracingServiceImplV2::ConnectConsumer(Consumer*, uid_t) {
  return nullptr;  // TODO
}

std::unique_ptr<TracingService::RelayEndpoint>
TracingServiceImplV2::ConnectRelayClient(RelayClientID) {
  return nullptr;  // TODO
}

void TracingServiceImplV2::On(M_SvcPrd_RegisterDataSource msg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  const DataSourceDescriptor& desc = msg.ds_descriptor;
  if (desc.name().empty()) {
    PERFETTO_DLOG("Received RegisterDataSource() with empty name");
    return;
  }
  const ProducerID producer_id = msg.producer.attrs().id;

  auto range = data_sources_.equal_range(desc.name());
  for (auto it = range.first; it != range.second; ++it) {
    if (it->second.producer == msg.producer &&
        it->second.descriptor.id() == desc.id()) {
      PERFETTO_ELOG(
          "Failed to register data source \"%s\". A data source with the "
          "same "
          "id %" PRIu64 " (name=\"%s\") is already registered for producer %d",
          desc.name().c_str(), desc.id(), it->second.descriptor.name().c_str(),
          producer_id);
      return;
    }
  }

  PERFETTO_DLOG("Producer %" PRIu16 " registered data source \"%s\"",
                producer_id, desc.name().c_str());
  data_sources_.emplace(desc.name(),
                        RegisteredDataSource{msg.producer, msg.ds_descriptor});

  for (auto& session : sessions_) {
    session.MaybeAddNewDataSourceToSession(desc, msg.producer);
  }
}

void TracingServiceImplV2::On(M_SvcPrd_UpdateDataSource) {}
void TracingServiceImplV2::On(M_SvcPrd_UnregisterDataSource msg) {
  UnregisterDataSource(msg.producer, msg.ds_name);
}
void TracingServiceImplV2::On(M_SvcPrd_ActivateTriggers) {}
void TracingServiceImplV2::On(M_SvcPrd_NotifyFlushDoneForProducer) {}

void TracingServiceImplV2::MaybeLogUploadEvent(
    const TraceConfig& cfg,
    const base::Uuid& uuid,
    PerfettoStatsdAtom atom,
    const std::string& trigger_name) {
  if (!ShouldLogEvent(cfg))
    return;

  PERFETTO_DCHECK(uuid);  // The UUID must be set at this point.
  android_stats::MaybeLogUploadEvent(atom, uuid.lsb(), uuid.msb(),
                                     trigger_name);
}

void TracingServiceImplV2::MaybeLogTriggerEvent(
    const TraceConfig& cfg,
    PerfettoTriggerAtom atom,
    const std::string& trigger_name) {
  if (!ShouldLogEvent(cfg))
    return;
  android_stats::MaybeLogTriggerEvent(atom, trigger_name);
}

namespace {

std::tuple<size_t /*shm_size*/, size_t /*page_size*/> EnsureValidShmSizes(
    size_t shm_size,
    size_t page_size) {
  // Theoretically the max page size supported by the ABI is 64KB.
  // However, the current implementation of TraceBuffer (the non-shared
  // userspace buffer where the service copies data) supports at most
  // 32K. Setting 64K "works" from the producer<>consumer viewpoint
  // but then causes the data to be discarded when copying it into
  // TraceBuffer.
  constexpr size_t kMaxPageSize = 32 * 1024;
  static_assert(kMaxPageSize <= SharedMemoryABI::kMaxPageSize, "");

  if (page_size == 0)
    page_size = TracingService::kDefaultShmPageSize;
  if (shm_size == 0)
    shm_size = TracingService::kDefaultShmSize;

  page_size = std::min<size_t>(page_size, kMaxPageSize);
  shm_size = std::min<size_t>(shm_size, TracingServiceImplV2::kMaxShmSize);

  // The tracing page size has to be multiple of 4K. On some systems (e.g. Mac
  // on Arm64) the system page size can be larger (e.g., 16K). That doesn't
  // matter here, because the tracing page size is just a logical partitioning
  // and does not have any dependencies on kernel mm syscalls (read: it's fine
  // to have trace page sizes of 4K on a system where the kernel page size is
  // 16K).
  bool page_size_is_valid = page_size >= SharedMemoryABI::kMinPageSize;
  page_size_is_valid &= page_size % SharedMemoryABI::kMinPageSize == 0;

  // Only allow power of two numbers of pages, i.e. 1, 2, 4, 8 pages.
  size_t num_pages = page_size / SharedMemoryABI::kMinPageSize;
  page_size_is_valid &= (num_pages & (num_pages - 1)) == 0;

  if (!page_size_is_valid || shm_size < page_size ||
      shm_size % page_size != 0) {
    return std::make_tuple(TracingService::kDefaultShmSize,
                           TracingService::kDefaultShmPageSize);
  }
  return std::make_tuple(shm_size, page_size);
}

bool IsCloneAllowed(uid_t cloner_uid, uid_t session_uid, int bugreport_score) {
  if (cloner_uid == 0)
    return true;  // Root is always allowed to clone everything.
  if (cloner_uid == session_uid)
    return true;  // Allow cloning if the uids match.
#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID)
  // On Android allow shell to clone sessions marked as exported for
  // bugreport. Dumpstate (invoked by adb bugreport) invokes commands as
  // shell.
  if (clone_uid == AID_SHELL && bugreport_score > 0)
    return true;
#else
  base::ignore_result(bugreport_score);
#endif
  return false;
}

bool ShouldLogEvent(const TraceConfig& cfg) {
  switch (cfg.statsd_logging()) {
    case TraceConfig::STATSD_LOGGING_ENABLED:
      return true;
    case TraceConfig::STATSD_LOGGING_DISABLED:
      return false;
    case TraceConfig::STATSD_LOGGING_UNSPECIFIED:
      break;
  }
  // For backward compatibility with older versions of perfetto_cmd.
  return cfg.enable_extra_guardrails();
}

std::optional<protozero::StringFilter::Policy> ConvertPolicy(
    TraceFilter::StringFilterPolicy policy) {
  switch (policy) {
    case TraceFilter::SFP_UNSPECIFIED:
      return std::nullopt;
    case TraceFilter::SFP_MATCH_REDACT_GROUPS:
      return protozero::StringFilter::Policy::kMatchRedactGroups;
    case TraceFilter::SFP_ATRACE_MATCH_REDACT_GROUPS:
      return protozero::StringFilter::Policy::kAtraceMatchRedactGroups;
    case TraceFilter::SFP_MATCH_BREAK:
      return protozero::StringFilter::Policy::kMatchBreak;
    case TraceFilter::SFP_ATRACE_MATCH_BREAK:
      return protozero::StringFilter::Policy::kAtraceMatchBreak;
    case TraceFilter::SFP_ATRACE_REPEATED_SEARCH_REDACT_GROUPS:
      return protozero::StringFilter::Policy::kAtraceRepeatedSearchRedactGroups;
  }
  return std::nullopt;
}

}  // namespace
}  // namespace perfetto
