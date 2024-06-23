#include "src/tracing/service/consumer_worker.h"

#include <unordered_set>

#if !PERFETTO_BUILDFLAG(PERFETTO_OS_WIN) && \
    !PERFETTO_BUILDFLAG(PERFETTO_OS_NACL)
#include <sys/uio.h>
#endif

#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID) || \
    PERFETTO_BUILDFLAG(PERFETTO_OS_LINUX) ||   \
    PERFETTO_BUILDFLAG(PERFETTO_OS_APPLE)
#define PERFETTO_HAS_CHMOD
#include <sys/stat.h>
#endif

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/tracing/core/consumer.h"
#include "perfetto/tracing/core/tracing_service_capabilities.h"
#include "protos/perfetto/common/tracing_service_state.gen.h"
#include "src/tracing/service/tracing_service_impl.h"
#include "src/tracing/service/utils.h"

namespace perfetto {

namespace {
constexpr int kMaxBuffersPerConsumer = 128;

constexpr int64_t kMinSecondsBetweenTracesGuardrail = 5 * 60;

constexpr uint32_t kMillisPerHour = 3600000;
constexpr uint32_t kMaxTracingDurationMillis = 7 * 24 * kMillisPerHour;
constexpr int kDefaultWriteIntoFilePeriodMs = 5000;

// These apply only if enable_extra_guardrails is true.
constexpr uint32_t kGuardrailsMaxTracingDurationMillis = 24 * kMillisPerHour;
constexpr uint32_t kGuardrailsMaxTracingBufferSizeKb = 128 * 1024;

#if PERFETTO_BUILDFLAG(PERFETTO_OS_WIN) || PERFETTO_BUILDFLAG(PERFETTO_OS_NACL)
struct iovec {
  void* iov_base;  // Address
  size_t iov_len;  // Block size
};

// Simple implementation of writev. Note that this does not give the atomicity
// guarantees of a real writev, but we don't depend on these (we aren't writing
// to the same file from another thread).
ssize_t writev(int fd, const struct iovec* iov, int iovcnt) {
  ssize_t total_size = 0;
  for (int i = 0; i < iovcnt; ++i) {
    ssize_t current_size = base::WriteAll(fd, iov[i].iov_base, iov[i].iov_len);
    if (current_size != static_cast<ssize_t>(iov[i].iov_len))
      return -1;
    total_size += current_size;
  }
  return total_size;
}

#define IOV_MAX 1024  // Linux compatible limit.

#endif  // PERFETTO_BUILDFLAG(PERFETTO_OS_WIN) ||
        // PERFETTO_BUILDFLAG(PERFETTO_OS_NACL)

// Used when TraceConfig.write_into_file == true and output_path is not empty.
base::ScopedFile CreateTraceFile(const std::string& path, bool overwrite) {
#if PERFETTO_BUILDFLAG(PERFETTO_OS_ANDROID) && \
    PERFETTO_BUILDFLAG(PERFETTO_ANDROID_BUILD)
  // This is NOT trying to preserve any security property, SELinux does that.
  // It just improves the actionability of the error when people try to save the
  // trace in a location that is not SELinux-allowed (a generic "permission
  // denied" vs "don't put it here, put it there").
  // These are the only SELinux approved dir for trace files that are created
  // directly by traced.
  static const char* kTraceDirBasePath = "/data/misc/perfetto-traces/";
  if (!base::StartsWith(path, kTraceDirBasePath)) {
    PERFETTO_ELOG("Invalid output_path %s. On Android it must be within %s.",
                  path.c_str(), kTraceDirBasePath);
    return base::ScopedFile();
  }
#endif
  // O_CREAT | O_EXCL will fail if the file exists already.
  const int flags = O_RDWR | O_CREAT | (overwrite ? O_TRUNC : O_EXCL);
  auto fd = base::OpenFile(path, flags, 0600);
  if (fd) {
#if defined(PERFETTO_HAS_CHMOD)
    // Passing 0644 directly above won't work because of umask.
    PERFETTO_CHECK(fchmod(*fd, 0644) == 0);
#endif
  } else {
    PERFETTO_PLOG("Failed to create %s", path.c_str());
  }
  return fd;
}

base::Status ValidateTraceConfig(const TraceConfig& cfg,
                                 const base::Uuid& uuid) {
  const uint32_t max_duration_ms = cfg.enable_extra_guardrails()
                                       ? kGuardrailsMaxTracingDurationMillis
                                       : kMaxTracingDurationMillis;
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

  {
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
        std::max(kGuardrailsMaxTracingBufferSizeKb,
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

  if (cfg.buffers_size() > kMaxBuffersPerConsumer) {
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

  return base::OkStatus();
}

}  // namespace

std::unique_ptr<TracingService::ConsumerEndpoint>
ConsumerWorker::ConnectConsumer(Consumer* consumer, uid_t uid) {
  auto endpoint = std::make_unique<ConsumerEndpointImpl>(
      this, task_runnerw_.task_runner(), consumer, uid);
  endpoint->PostOnConnect();
  return std::unique_ptr<ConsumerEndpoint>(std::move(endpoint));
}

base::Status ConsumerWorker::EnableTracing(
    ConsumerWorker::ConsumerEndpointImpl* consumer,
    const TraceConfig& cfg,
    base::ScopedFile fd) {
  // If the producer is specifying a UUID, respect that (at least for the first
  // snapshot). Otherwise generate a new UUID.
  base::Uuid uuid(cfg.trace_uuid_lsb(), cfg.trace_uuid_msb());
  if (!uuid)
    uuid = base::Uuidv4();

  PERFETTO_DLOG("Enabling tracing for consumer %p, UUID: %s",
                reinterpret_cast<void*>(consumer),
                uuid.ToPrettyString().c_str());
  MaybeLogUploadEvent(cfg, uuid, PerfettoStatsdAtom::kTracedEnableTracing);

  // Scope |tracing_session| to this block to prevent accidental use of a null
  // pointer later in this function.
  {
    TracingSessionData* tracing_session =
        GetTracingSessionData(consumer->tracing_session_id_);
    if (tracing_session) {
      MaybeLogUploadEvent(
          cfg, uuid,
          PerfettoStatsdAtom::kTracedEnableTracingExistingTraceSession);
      return PERFETTO_SVC_ERR(
          "A Consumer is trying to EnableTracing() but another tracing "
          "session is already active (forgot a call to FreeBuffers() ?)");
    }
  }

  base::Status res = ValidateTraceConfig(cfg, uuid);
  if (!res.ok()) {
    return res;
  }

  if (cfg.enable_extra_guardrails()) {
    // unique_session_name can be empty
    const std::string& name = cfg.unique_session_name();
    int64_t now_s = base::GetBootTimeS().count();

    // Remove any entries where the time limit has passed so this map doesn't
    // grow indefinitely:
    std::map<std::string, int64_t>& sessions = session_to_last_trace_s_;
    for (auto it = sessions.cbegin(); it != sessions.cend();) {
      if (now_s - it->second > kMinSecondsBetweenTracesGuardrail) {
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
          name.c_str(), kMinSecondsBetweenTracesGuardrail, now_s - previous_s);
    }
  }

  base::ScopedFile write_into_file;
  uint32_t write_period_ms = 0;
  uint64_t max_file_size_bytes = 0;
  if (cfg.write_into_file()) {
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
    write_into_file = std::move(fd);
    write_period_ms = cfg.file_write_period_ms();
    if (write_period_ms == 0)
      write_period_ms = kDefaultWriteIntoFilePeriodMs;
    if (write_period_ms < min_write_period_ms_)
      write_period_ms = min_write_period_ms_;
    max_file_size_bytes = cfg.max_file_size_bytes();
  }

  consumer->tracing_session_id_ = ++last_tracing_session_id_;

  auto [it, inserted] = tracing_sessions_.emplace(consumer->tracing_session_id_,
                                                  TracingSessionData());
  PERFETTO_CHECK(inserted);
  it->second.uid = consumer->uid_;
  it->second.weak_consumer = consumer->GetWeakPtr();
  it->second.write_into_file = std::move(write_into_file);
  it->second.write_period_ms = write_period_ms;
  it->second.max_file_size_bytes = max_file_size_bytes;

  service_->EnableTracing(cfg, uuid, consumer->tracing_session_id_,
                          consumer->uid_,
                          consumer->XXX_observable_events_mask_);

  return base::OkStatus();
}

void ConsumerWorker::ErrorEnablingTracing(TracingSessionID tsid,
                                          std::string err) {
  task_runnerw_.PostTask([this, tsid, err] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);

    if (!tracing_session) {
      return;
    }

    if (tracing_session->weak_consumer) {
      tracing_session->weak_consumer->NotifyOnTracingDisabled(err);
      tracing_session->weak_consumer->tracing_session_id_ = 0;
    }

    tracing_sessions_.erase(tsid);
  });
}

void ConsumerWorker::TellMeFreeBuffers(TracingSessionID tsid) {
  task_runnerw_.PostTask([tsid, this] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session || !tracing_session->write_into_file) {
      service_->FinalWriteDone(tsid);
      return;
    }

    tracing_session->final_write = true;
  });
}

void ConsumerWorker::FreeBuffers(TracingSessionID tsid) {
  service_->FreeBuffers(tsid);
  // XXX The final write code path should erase the tracing session from the
  // buffer. Make sure that it always happens.
}

void ConsumerWorker::DisconnectConsumer(
    ConsumerWorker::ConsumerEndpointImpl* consumer) {
  PERFETTO_DLOG("Consumer %p disconnected", reinterpret_cast<void*>(consumer));
  service_->DisconnectConsumer(consumer->tracing_session_id_);
  // XXX The code path to remove the tracing session here should be the same as
  // FreeBuffers().
  if (consumer->tracing_session_id_) {
    tracing_sessions_.erase(consumer->tracing_session_id_);
  }
  consumer->tracing_session_id_ = 0;
}

bool ConsumerWorker::DetachConsumer(
    ConsumerWorker::ConsumerEndpointImpl* consumer,
    std::string key) {
  PERFETTO_DLOG("Consumer %p detached", reinterpret_cast<void*>(consumer));

  TracingSessionData* tracing_session =
      GetTracingSessionData(consumer->tracing_session_id_);
  if (!tracing_session) {
    return false;
  }

  if (GetDetachedSession(consumer->uid_, key)) {
    PERFETTO_ELOG("Another session has been detached with the same key \"%s\"",
                  key.c_str());
    return false;
  }

  tracing_session->detach_key = key;
  tracing_session->weak_consumer = {};
  consumer->tracing_session_id_ = 0;

  service_->SetObservableEventsMask(consumer->tracing_session_id_, 0);

  return true;
}

bool ConsumerWorker::AttachConsumer(
    ConsumerWorker::ConsumerEndpointImpl* consumer,
    std::string key) {
  if (consumer->tracing_session_id_) {
    PERFETTO_ELOG(
        "Cannot reattach consumer to session %s"
        " while it already attached tracing session ID %" PRIu64,
        key.c_str(), consumer->tracing_session_id_);
    return false;
  }

  std::optional<TracingSessionID> tsid =
      GetDetachedSession(consumer->uid_, key);
  if (!tsid.has_value()) {
    PERFETTO_ELOG("No session for user with key \"%s\"", key.c_str());
    return false;
  }

  TracingSessionData* tracing_session = GetTracingSessionData(*tsid);

  tracing_session->weak_consumer = consumer->GetWeakPtr();
  consumer->tracing_session_id_ = *tsid;

  service_->SetObservableEventsMask(consumer->tracing_session_id_,
                                    consumer->XXX_observable_events_mask_);

  service_->AttachTracingSession(consumer->tracing_session_id_);
  return true;
}

void ConsumerWorker::OnAttach(TracingSessionID tsid,
                              bool success,
                              TraceConfig config) {
  task_runnerw_.PostTask([this, tsid, success, config = std::move(config)] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session) {
      return;
    }

    if (tracing_session->weak_consumer) {
      tracing_session->weak_consumer->consumer_->OnAttach(success, config);
    }
  });
}

bool ConsumerWorker::GetStats(TracingSessionID tsid) {
  TracingSessionData* tracing_session = GetTracingSessionData(tsid);
  if (!tracing_session) {
    return false;
  }
  service_->GetStats(tsid);
  return true;
}

void ConsumerWorker::OnTraceStats(TracingSessionID tsid,
                                  bool success,
                                  TraceStats stats) {
  task_runnerw_.PostTask([this, tsid, success, stats = std::move(stats)] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session) {
      return;
    }

    if (tracing_session->weak_consumer) {
      tracing_session->weak_consumer->consumer_->OnTraceStats(success, stats);
    }
  });
}

base::Status ConsumerWorker::FlushAndCloneSession(
    ConsumerWorker::ConsumerEndpointImpl* consumer,
    TracingSessionID tsid,
    bool skip_trace_filter,
    bool for_bugreport) {
  if (consumer->tracing_session_id_) {
    return PERFETTO_SVC_ERR(
        "The consumer is already attached to another tracing session");
  }

  TracingSessionID dst_tsid = ++last_tracing_session_id_;
  consumer->tracing_session_id_ = dst_tsid;
  auto it_and_inserted =
      tracing_sessions_.emplace(dst_tsid, TracingSessionData());
  PERFETTO_CHECK(it_and_inserted.second);
  it_and_inserted.first->second.uid = consumer->uid_;
  it_and_inserted.first->second.weak_consumer = consumer->GetWeakPtr();
  service_->FlushAndCloneSession(consumer->uid_, tsid, dst_tsid,
                                 skip_trace_filter, for_bugreport);
  return base::OkStatus();
}

void ConsumerWorker::ChangeTraceConfig(TracingSessionID tsid,
                                       const TraceConfig& updated_cfg) {
  service_->ChangeTraceConfig(tsid, updated_cfg);
}

void ConsumerWorker::StartTracing(TracingSessionID tsid) {
  service_->StartTracing(tsid);
}

void ConsumerWorker::DisableTracing(TracingSessionID tsid) {
  service_->DisableTracing(tsid);
}

void ConsumerWorker::ObserveEvents(TracingSessionID tsid,
                                   uint32_t events_mask) {
  service_->SetObservableEventsMask(tsid, events_mask);
  service_->ObserveEvents(tsid);
}

void ConsumerWorker::Flush(TracingSessionID tsid,
                           uint32_t timeout_ms,
                           ConsumerEndpoint::FlushCallback callback,
                           FlushFlags flush_flags) {
  // XXX Is capturing this safe?
  auto wrapped_callback = [this, callback = std::move(callback)](bool success) {
    task_runnerw_.PostTask(
        [callback = std::move(callback), success] { callback(success); });
  };
  service_->Flush(tsid, timeout_ms, std::move(wrapped_callback), flush_flags);
}

void ConsumerWorker::ReadBuffersIntoConsumer(TracingSessionID tsid) {
  TracingSessionData* tracing_session = GetTracingSessionData(tsid);
  if (!tracing_session) {
    return;
  }
  ConsumerEndpointImpl* consumer = tracing_session->weak_consumer.get();
  if (!consumer) {
    return;
  }

  if (tracing_session->write_into_file) {
    // If the consumer enabled tracing and asked to save the contents into the
    // passed file makes little sense to also try to read the buffers over IPC,
    // as that would just steal data from the periodic draining task.
    PERFETTO_ELOG("Consumer trying to read from write_into_file session.");
    return;
  }

  service_->ReadBuffersIntoConsumer(tsid);
}

void ConsumerWorker::OnReadBuffersIntoConsumer(TracingSessionID tsid,
                                               bool success,
                                               std::vector<TracePacket> packets,
                                               bool has_more) {
  task_runnerw_.PostTask([this, tsid, success,
                          packets = std::make_shared<std::vector<TracePacket>>(
                              std::move(
                                  packets)) /*XXX see if we can avoid it*/,
                          has_more] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session) {
      return;
    }
    ConsumerEndpointImpl* consumer = tracing_session->weak_consumer.get();
    if (!consumer) {
      return;
    }

    if (has_more) {
      task_runnerw_.PostTask([this, tsid] { ReadBuffersIntoConsumer(tsid); });
    }

    if (!success) {
      consumer->OnTraceData({}, /* has_more = */ false);
      return;
    }

    consumer->OnTraceData(std::move(*packets), has_more);
  });
}

void ConsumerWorker::CloneDone(TracingSessionID tsid,
                               const Consumer::OnSessionClonedArgs& args) {
  task_runnerw_.PostTask([this, tsid, args] {
    ConsumerWorker::ConsumerEndpointImpl* consumer = nullptr;
    {
      TracingSessionData* tracing_session = GetTracingSessionData(tsid);
      if (!tracing_session) {
        return;
      }
      consumer = tracing_session->weak_consumer.get();
    }

    if (!consumer) {
      tracing_sessions_.erase(tsid);
      if (args.success) {
        service_->FreeBuffers(tsid);
      }
      return;
    }

    consumer->consumer_->OnSessionCloned({args.success, args.error, args.uuid});

    if (!args.success) {
      tracing_sessions_.erase(tsid);
      consumer->tracing_session_id_ = 0;
    }
  });
}

void ConsumerWorker::OnObservableEvents(TracingSessionID tsid,
                                        ObservableEvents events) {
  task_runnerw_.PostTask([this, tsid, events] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session) {
      return;
    }
    ConsumerEndpointImpl* consumer = tracing_session->weak_consumer.get();

    if (!consumer) {
      return;
    }

    consumer->consumer_->OnObservableEvents(events);
  });
}

void ConsumerWorker::NotifyOnTracingDisabled(TracingSessionID tsid,
                                             const std::string& error) {
  task_runnerw_.PostTask([this, tsid, error] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session) {
      return;
    }
    ConsumerEndpointImpl* consumer = tracing_session->weak_consumer.get();

    if (!consumer) {
      tracing_sessions_.erase(tsid);
      return;
    }

    consumer->NotifyOnTracingDisabled(error);
  });
}

void ConsumerWorker::FinalWrite(TracingSessionID tsid) {
  task_runnerw_.PostTask([this, tsid] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session) {
      return;
    }

    if (!tracing_session->write_into_file) {
      service_->FinalWriteDone(tsid);
    }

    tracing_session->final_write = true;
    task_runnerw_.PostTask([this, tsid] { ReadBuffersIntoFile(tsid); });
  });
}

void ConsumerWorker::StartReadBufferIntoFile(TracingSessionID tsid) {
  task_runnerw_.PostTask([this, tsid] {
    TracingSessionData* tracing_session = GetTracingSessionData(tsid);
    if (!tracing_session) {
      return;
    }

    task_runnerw_.PostDelayedTask(
        [this, tsid] { ReadBuffersIntoFile(tsid); },
        tracing_session->delay_to_next_write_period_ms());
  });
}

void ConsumerWorker::ReadBuffersIntoFile(TracingSessionID tsid) {
  TracingSessionData* tracing_session = GetTracingSessionData(tsid);
  if (!tracing_session) {
    // This will be hit systematically from the PostDelayedTask. Avoid logging,
    // it would be just spam.
    return;
  }

  // This can happen if the file is closed by a previous task because it reaches
  // |max_file_size_bytes|.
  if (!tracing_session->write_into_file) {
    return;
  }

  /*
   * XXX handle this case.
  if (IsWaitingForTrigger(tracing_session))
    return false;
    */

  // ReadBuffers() can allocate memory internally, for filtering. By limiting
  // the data that ReadBuffers() reads to kWriteIntoChunksSize per iteration,
  // we limit the amount of memory used on each iteration.
  service_->StartReadBuffers(tsid, TracingServiceImpl::kWriteIntoFileChunkSize);

  return;
}

void ConsumerWorker::DoneReadBuffer(TracingSessionID tsid,
                                    bool success,
                                    std::vector<TracePacket> packets,
                                    bool has_more) {
  task_runnerw_.PostTask(
      [this, tsid, success,
       packets = std::make_shared<std::vector<TracePacket>>(
           std::move(packets)) /* XXX se if we can avoid it*/,
       has_more] {
        TracingSessionData* tracing_session = GetTracingSessionData(tsid);
        if (!tracing_session) {
          // This will be hit systematically from the PostDelayedTask. Avoid
          // logging, it would be just spam.
          return;
        }

        if (!success) {
          if (tracing_session->final_write) {
            service_->FinalWriteDone(tsid);
          }
          return;
        }

        bool stop_writing_into_file =
            WriteIntoFile(tracing_session, std::move(*packets));

        if (stop_writing_into_file || tracing_session->write_period_ms == 0) {
          // Ensure all data was written to the file before we close it.
          base::FlushFile(tracing_session->write_into_file.get());
          tracing_session->write_into_file.reset();
          tracing_session->write_period_ms = 0;
          service_->FileFull(tsid);
          if (tracing_session->final_write) {
            service_->FinalWriteDone(tsid);
          }
          return;
        }

        if (has_more) {
          task_runnerw_.PostTask([this, tsid] { ReadBuffersIntoFile(tsid); });
          return;
        }

        if (tracing_session->final_write) {
          service_->FinalWriteDone(tsid);
          return;
        }

        task_runnerw_.PostDelayedTask(
            [this, tsid] { ReadBuffersIntoFile(tsid); },
            tracing_session->delay_to_next_write_period_ms());
      });
}

bool ConsumerWorker::WriteIntoFile(TracingSessionData* tracing_session,
                                   std::vector<TracePacket> packets) {
  if (!tracing_session->write_into_file) {
    return false;
  }
  const uint64_t max_size = tracing_session->max_file_size_bytes
                                ? tracing_session->max_file_size_bytes
                                : std::numeric_limits<size_t>::max();

  size_t total_slices = 0;
  for (const TracePacket& packet : packets) {
    total_slices += packet.slices().size();
  }
  // When writing into a file, the file should look like a root trace.proto
  // message. Each packet should be prepended with a proto preamble stating
  // its field id (within trace.proto) and size. Hence the addition below.
  const size_t max_iovecs = total_slices + packets.size();

  size_t num_iovecs = 0;
  bool stop_writing_into_file = false;
  std::unique_ptr<struct iovec[]> iovecs(new struct iovec[max_iovecs]);
  size_t num_iovecs_at_last_packet = 0;
  uint64_t bytes_about_to_be_written = 0;
  for (TracePacket& packet : packets) {
    std::tie(iovecs[num_iovecs].iov_base, iovecs[num_iovecs].iov_len) =
        packet.GetProtoPreamble();
    bytes_about_to_be_written += iovecs[num_iovecs].iov_len;
    num_iovecs++;
    for (const Slice& slice : packet.slices()) {
      // writev() doesn't change the passed pointer. However, struct iovec
      // take a non-const ptr because it's the same struct used by readv().
      // Hence the const_cast here.
      char* start = static_cast<char*>(const_cast<void*>(slice.start));
      bytes_about_to_be_written += slice.size;
      iovecs[num_iovecs++] = {start, slice.size};
    }

    if (tracing_session->bytes_written_into_file + bytes_about_to_be_written >=
        max_size) {
      stop_writing_into_file = true;
      num_iovecs = num_iovecs_at_last_packet;
      break;
    }

    num_iovecs_at_last_packet = num_iovecs;
  }
  PERFETTO_DCHECK(num_iovecs <= max_iovecs);
  int fd = *tracing_session->write_into_file;

  uint64_t total_wr_size = 0;

  // writev() can take at most IOV_MAX entries per call. Batch them.
  constexpr size_t kIOVMax = IOV_MAX;
  for (size_t i = 0; i < num_iovecs; i += kIOVMax) {
    int iov_batch_size = static_cast<int>(std::min(num_iovecs - i, kIOVMax));
    ssize_t wr_size = PERFETTO_EINTR(writev(fd, &iovecs[i], iov_batch_size));
    if (wr_size <= 0) {
      PERFETTO_PLOG("writev() failed");
      stop_writing_into_file = true;
      break;
    }
    total_wr_size += static_cast<size_t>(wr_size);
  }

  tracing_session->bytes_written_into_file += total_wr_size;

  PERFETTO_DLOG("Draining into file, written: %" PRIu64 " KB, stop: %d",
                (total_wr_size + 1023) / 1024, stop_writing_into_file);
  return stop_writing_into_file;
}

std::optional<TracingSessionID> ConsumerWorker::GetDetachedSession(
    uid_t uid,
    const std::string& key) {
  for (auto& kv : tracing_sessions_) {
    TracingSessionData* session = &kv.second;
    if (session->uid == uid && session->detach_key == key) {
      return kv.first;
    }
  }
  return std::nullopt;
}

ConsumerWorker::TracingSessionData* ConsumerWorker::GetTracingSessionData(
    TracingSessionID tsid) {
  if (!tsid) {
    return nullptr;
  }
  auto it = tracing_sessions_.find(tsid);
  if (it == tracing_sessions_.end())
    return nullptr;
  return &it->second;
}

void ConsumerWorker::QueryServiceState(
    ConsumerEndpoint::QueryServiceStateArgs args,
    ConsumerEndpoint::QueryServiceStateCallback callback) {
  service_->QueryServiceState(args, std::move(callback));
}

void ConsumerWorker::DoneQueryServiceState(
    TracingServiceState svc_state,
    ConsumerEndpoint::QueryServiceStateCallback callback) {
  task_runnerw_.PostTask(
      [svc_state = std::move(svc_state), callback = std::move(callback)] {
        callback(true, std::move(svc_state));
      });
}

void ConsumerWorker::SetMinWritePeriodMsForTesting(uint32_t val) {
  task_runnerw_.PostTask([this, val] { min_write_period_ms_ = val; });
}

////////////////////////////////////////////////////////////////////////////////
// TracingServiceImpl::ConsumerEndpointImpl implementation
////////////////////////////////////////////////////////////////////////////////

ConsumerWorker::ConsumerEndpointImpl::ConsumerEndpointImpl(
    ConsumerWorker* consumer_worker,
    base::TaskRunner* task_runner,
    Consumer* consumer,
    uid_t uid)
    : task_runner_(task_runner),
      consumer_worker_(consumer_worker),
      consumer_(consumer),
      uid_(uid),
      task_runnerw_(task_runner),
      weak_ptr_factory_(this) {}

ConsumerWorker::ConsumerEndpointImpl::~ConsumerEndpointImpl() {
  consumer_worker_->DisconnectConsumer(this);
  consumer_->OnDisconnect();
}

void ConsumerWorker::ConsumerEndpointImpl::NotifyOnTracingDisabled(
    const std::string& error) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  task_runnerw_.PostTask(
      [this, error] { consumer_->OnTracingDisabled(error); });
}

void ConsumerWorker::ConsumerEndpointImpl::PostOnConnect() {
  task_runnerw_.PostTask([this] { consumer_->OnConnect(); });
}

void ConsumerWorker::ConsumerEndpointImpl::EnableTracing(const TraceConfig& cfg,
                                                         base::ScopedFile fd) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto status = consumer_worker_->EnableTracing(this, cfg, std::move(fd));

  if (!status.ok()) {
    NotifyOnTracingDisabled(status.message());
  }
}

void ConsumerWorker::ConsumerEndpointImpl::ChangeTraceConfig(
    const TraceConfig& cfg) {
  if (!tracing_session_id_) {
    PERFETTO_LOG(
        "Consumer called ChangeTraceConfig() but tracing was "
        "not active");
    return;
  }
  consumer_worker_->ChangeTraceConfig(tracing_session_id_, cfg);
}

void ConsumerWorker::ConsumerEndpointImpl::StartTracing() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (!tracing_session_id_) {
    PERFETTO_LOG("Consumer called StartTracing() but tracing was not active");
    return;
  }
  consumer_worker_->StartTracing(tracing_session_id_);
}

void ConsumerWorker::ConsumerEndpointImpl::DisableTracing() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (!tracing_session_id_) {
    PERFETTO_LOG("Consumer called DisableTracing() but tracing was not active");
    return;
  }
  consumer_worker_->DisableTracing(tracing_session_id_);
}

void ConsumerWorker::ConsumerEndpointImpl::ReadBuffers() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (!tracing_session_id_) {
    PERFETTO_LOG("Consumer called ReadBuffers() but tracing was not active");
    consumer_->OnTraceData({}, /* has_more = */ false);
    return;
  }
  consumer_worker_->ReadBuffersIntoConsumer(tracing_session_id_);
}

void ConsumerWorker::ConsumerEndpointImpl::OnTraceData(
    std::vector<TracePacket> packets,
    bool has_more) {
  consumer_->OnTraceData(std::move(packets), has_more);
}

void ConsumerWorker::ConsumerEndpointImpl::FreeBuffers() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (!tracing_session_id_) {
    PERFETTO_LOG("Consumer called FreeBuffers() but tracing was not active");
    return;
  }
  consumer_worker_->FreeBuffers(tracing_session_id_);
  tracing_session_id_ = 0;
}

void ConsumerWorker::ConsumerEndpointImpl::Flush(uint32_t timeout_ms,
                                                 FlushCallback callback,
                                                 FlushFlags flush_flags) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (!tracing_session_id_) {
    PERFETTO_LOG("Consumer called Flush() but tracing was not active");
    return;
  }
  consumer_worker_->Flush(tracing_session_id_, timeout_ms, callback,
                          flush_flags);
}

void ConsumerWorker::ConsumerEndpointImpl::Detach(const std::string& key) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  bool success = consumer_worker_->DetachConsumer(this, key);

  task_runnerw_.PostTask([this, success] { consumer_->OnDetach(success); });
}

void ConsumerWorker::ConsumerEndpointImpl::Attach(const std::string& key) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  bool res = consumer_worker_->AttachConsumer(this, key);

  if (!res) {
    task_runnerw_.PostTask(
        [this] { consumer_->OnAttach(false, TraceConfig()); });
  }
}

void ConsumerWorker::ConsumerEndpointImpl::GetTraceStats() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  bool res = consumer_worker_->GetStats(tracing_session_id_);
  if (!res) {
    task_runnerw_.PostTask([this] { consumer_->OnTraceStats(false, {}); });
  }
}

void ConsumerWorker::ConsumerEndpointImpl::ObserveEvents(uint32_t events_mask) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  XXX_observable_events_mask_ = events_mask;
  consumer_worker_->ObserveEvents(tracing_session_id_,
                                  XXX_observable_events_mask_);
}

void ConsumerWorker::ConsumerEndpointImpl::QueryServiceState(
    QueryServiceStateArgs args,
    QueryServiceStateCallback callback) {
  consumer_worker_->QueryServiceState(args, std::move(callback));
}

void ConsumerWorker::ConsumerEndpointImpl::QueryCapabilities(
    QueryCapabilitiesCallback callback) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  TracingServiceCapabilities caps;
  caps.set_has_query_capabilities(true);
  caps.set_has_trace_config_output_path(true);
  caps.set_has_clone_session(true);
  caps.add_observable_events(ObservableEvents::TYPE_DATA_SOURCES_INSTANCES);
  caps.add_observable_events(ObservableEvents::TYPE_ALL_DATA_SOURCES_STARTED);
  caps.add_observable_events(ObservableEvents::TYPE_CLONE_TRIGGER_HIT);
  static_assert(
      ObservableEvents::Type_MAX == ObservableEvents::TYPE_CLONE_TRIGGER_HIT,
      "");
  callback(caps);
}

void ConsumerWorker::ConsumerEndpointImpl::SaveTraceForBugreport(
    SaveTraceForBugreportCallback consumer_callback) {
  consumer_callback(false,
                    "SaveTraceForBugreport is deprecated. Use "
                    "CloneSession(kBugreportSessionId) instead.");
}

void ConsumerWorker::ConsumerEndpointImpl::CloneSession(TracingSessionID tsid,
                                                        CloneSessionArgs args) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // FlushAndCloneSession will call OnSessionCloned after the async flush.
  base::Status result = consumer_worker_->FlushAndCloneSession(
      this, tsid, args.skip_trace_filter, args.for_bugreport);

  if (!result.ok()) {
    consumer_->OnSessionCloned({false, result.message(), {}});
  }
}

////////////////////////////////////////////////////////////////////////////////
// TracingServiceImpl::ProducerEndpointImpl implementation
////////////////////////////////////////////////////////////////////////////////

}  // namespace perfetto
