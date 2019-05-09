/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/public/internal/tracing_muxer_impl.h"

#include <atomic>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/base/thread_checker.h"
#include "perfetto/public/data_source.h"
#include "perfetto/public/internal/data_source_internal.h"
#include "perfetto/public/trace_writer_base.h"
#include "perfetto/public/tracing.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/core/trace_writer.h"
#include "perfetto/tracing/core/tracing_service.h"
#include "src/public/internal/in_process_tracing_backend.h"
#include "src/public/internal/system_tracing_backend.h"

namespace perfetto {
namespace internal {

// ----- Begin of TracingMuxerImpl::ProducerImpl
TracingMuxerImpl::ProducerImpl::ProducerImpl(TracingMuxerImpl* muxer,
                                             TracingBackendId backend_id)
    : muxer_(muxer), backend_id_(backend_id) {}
TracingMuxerImpl::ProducerImpl::~ProducerImpl() = default;

void TracingMuxerImpl::ProducerImpl::Initialize(
    std::unique_ptr<ProducerEndpoint> endpoint) {
  service_ = std::move(endpoint);
}

void TracingMuxerImpl::ProducerImpl::OnConnect() {
  PERFETTO_DLOG("Producer connected");
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_DCHECK(!connected_);
  connected_ = true;
  muxer_->UpdateDataSourcesOnAllBackends();
}

void TracingMuxerImpl::ProducerImpl::OnDisconnect() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  connected_ = false;
  PERFETTO_DFATAL("Producer::OnDisconnect not implemented");  // TODO.
}

void TracingMuxerImpl::ProducerImpl::OnTracingSetup() {}

void TracingMuxerImpl::ProducerImpl::SetupDataSource(DataSourceInstanceID,
                                                     const DataSourceConfig&) {}

void TracingMuxerImpl::ProducerImpl::StartDataSource(
    DataSourceInstanceID id,
    const DataSourceConfig& cfg) {
  muxer_->StartDataSource(backend_id_, id, cfg);
}

void TracingMuxerImpl::ProducerImpl::StopDataSource(DataSourceInstanceID id) {
  muxer_->StopDataSource(id);
}

void TracingMuxerImpl::ProducerImpl::Flush(FlushRequestID,
                                           const DataSourceInstanceID*,
                                           size_t) {
  // TODO plumb flush.
}
// ----- End of TracingMuxerImpl::ProducerImpl methods.

// ----- Begin of TracingMuxerImpl::ConsumerImpl
TracingMuxerImpl::ConsumerImpl::ConsumerImpl(TracingMuxerImpl* muxer,
                                             TracingBackendId backend_id,
                                             TracingSessionGlobalID session_id)
    : muxer_(muxer), backend_id_(backend_id), session_id_(session_id) {}

TracingMuxerImpl::ConsumerImpl::~ConsumerImpl() = default;

void TracingMuxerImpl::ConsumerImpl::Initialize(
    std::unique_ptr<ConsumerEndpoint> endpoint) {
  service_ = std::move(endpoint);
}

void TracingMuxerImpl::ConsumerImpl::OnConnect() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_DCHECK(!connected_);
  connected_ = true;

  // If the API client requested to start tracing before we connected, start the
  // session now.
  if (pending_config_)
    muxer_->StartTracingSession(session_id_, std::move(pending_config_));
}

void TracingMuxerImpl::ConsumerImpl::OnDisconnect() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  // It shouldn't be necessary to call StopTracingSession. If we get this call
  // it means that the service did shutdown before us, so there is no point
  // trying it to ask it to stop the session. We should just remember to cleanup
  // the consumer vector.
  connected_ = false;
}

void TracingMuxerImpl::ConsumerImpl::OnTracingDisabled() {}

void TracingMuxerImpl::ConsumerImpl::OnTraceData(std::vector<TracePacket>,
                                                 bool) {}

// The callbacks below are not used.
void TracingMuxerImpl::ConsumerImpl::OnDetach(bool) {}
void TracingMuxerImpl::ConsumerImpl::OnAttach(bool, const TraceConfig&) {}
void TracingMuxerImpl::ConsumerImpl::OnTraceStats(bool, const TraceStats&) {}
void TracingMuxerImpl::ConsumerImpl::OnObservableEvents(
    const ObservableEvents&) {}
// ----- End of TracingMuxerImpl::ConsumerImpl

// ----- Begin of TracingMuxerImpl::TracingSessionImpl
TracingMuxerImpl::TracingSessionImpl::TracingSessionImpl(
    TracingMuxerImpl* muxer,
    TracingSessionGlobalID session_id,
    const TraceConfig& trace_config)
    : muxer_(muxer),
      session_id_(session_id),
      trace_config_(new TraceConfig(trace_config)) {}

TracingMuxerImpl::TracingSessionImpl::~TracingSessionImpl() {
  Stop();
}

// Can be called from any thread.
void TracingMuxerImpl::TracingSessionImpl::Start() {
  auto* muxer = muxer_;
  auto session_id = session_id_;
  std::shared_ptr<TraceConfig> trace_config = trace_config_;
  muxer->task_runner_->PostTask([muxer, session_id, trace_config] {
    muxer->StartTracingSession(session_id, trace_config);
  });
}

// Can be called from any thread.
void TracingMuxerImpl::TracingSessionImpl::Stop() {
  auto* muxer = muxer_;
  auto session_id = session_id_;
  muxer->task_runner_->PostTask(
      [muxer, session_id] { muxer->StopTracingSession(session_id); });
}
// ----- End of TracingMuxerImpl::TracingSessionImpl

// static
TracingMuxer* TracingMuxer::instance_ = nullptr;

// This is called by perfetto::Tracing::Initialize().
// Can be called on any thread. Typically, but not necessarily, that will be
// the embedder's main thread.
TracingMuxerImpl::TracingMuxerImpl(const TracingInitArgs& args)
    : TracingMuxer(args.platform) {
  PERFETTO_CHECK(args.platform);
  PERFETTO_DETACH_FROM_THREAD(thread_checker_);

  // Create the thread where the muxer and all the producers will live.
  task_runner_ = args.platform->CreateTaskRunner({});

  // Run the initializer on that thread.
  task_runner_->PostTask([this, args] { Initialize(args); });
}

void TracingMuxerImpl::Initialize(const TracingInitArgs& args) {
  PERFETTO_DCHECK_THREAD(thread_checker_);  // Rebind the thread checker.

  auto add_backend = [this](TracingBackend* backend, BackendType type) {
    backends_.emplace_back();
    RegisteredBackend& rb = backends_.back();
    TracingBackendId backend_id = backends_.size();  // Id is one-based.
    rb.backend = backend;
    rb.id = backend_id;
    rb.type = type;
    rb.producer.reset(new ProducerImpl(this, backend_id));
    rb.producer->Initialize(
        rb.backend->ConnectProducer(rb.producer.get(), task_runner_.get()));
  };

  if (args.backends & kSystemBackend)
    add_backend(SystemTracingBackend::GetInstance(), kSystemBackend);

  if (args.backends & kInProcessBackend)
    add_backend(InProcessTracingBackend::GetInstance(), kInProcessBackend);

  if (args.backends & kCustomBackend) {
    PERFETTO_CHECK(args.custom_backend);
    add_backend(args.custom_backend, kCustomBackend);
  }

  if (args.backends & ~(kSystemBackend | kInProcessBackend | kCustomBackend)) {
    PERFETTO_FATAL("Unsupported tracing backend type");
  }
}

// Can be called from any thread.
bool TracingMuxerImpl::RegisterDataSource(
    const DataSourceDescriptor& descriptor,
    DataSourceFactory factory,
    DataSourceStaticState* static_state) {
  static std::atomic<uint32_t> last_id{};
  uint32_t new_id = ++last_id;
  // TODO is this id 0-based or 1-based?
  if (new_id >= kMaxDataSources - 1) {
    PERFETTO_DLOG(
        "RegisterDataSource failed: too many data sources already registered");
    return false;
  }
  static_state->id = new_id;

  task_runner_->PostTask([this, descriptor, factory, static_state] {
    data_sources_.emplace_back();
    RegisteredDataSource& rds = data_sources_.back();
    rds.descriptor = descriptor;
    rds.factory = factory;
    rds.static_state = static_state;
    UpdateDataSourcesOnAllBackends();
  });
  return true;
}

// Called by the service of one of the backends.
void TracingMuxerImpl::StartDataSource(TracingBackendId backend_id,
                                       DataSourceInstanceID instance_id,
                                       const DataSourceConfig& cfg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_DLOG("Starting data source %" PRIu64 " %s", instance_id,
                cfg.name().c_str());

  for (const auto& rds : data_sources_) {
    if (rds.descriptor.name() != cfg.name())
      continue;

    DataSourceStaticState& static_state = *rds.static_state;
    for (uint32_t i = 0; i < kMaxDataSourceInstances; i++) {
      if (static_state.valid_instances & (1 << i))
        continue;

      static_assert(
          sizeof(static_state.instances[i]) >= sizeof(DataSourceState),
          "instances[] size mismatch");
      auto* internal_state = new (&static_state.instances[i]) DataSourceState{};

      {
        std::lock_guard<std::mutex> guard(internal_state->lock);
        static_assert(
            std::is_same<decltype(internal_state->data_source_instance_id),
                         DataSourceInstanceID>::value,
            "data_source_instance_id type mismatch");
        internal_state->backend_id = backend_id;
        internal_state->data_source_instance_id = instance_id;
        internal_state->buffer_id =
            static_cast<internal::BufferId>(cfg.target_buffer());
        internal_state->data_source = rds.factory();
      }
      // TODO: does this need to be a comp-xcgh? Shouldn't be accessedd
      // cross-thread though.
      static_state.valid_instances |= (1 << i);

      // TODO: move to SetupDataSource.
      internal_state->data_source->OnSetup(DataSourceBase::SetupArgs{&cfg});
      internal_state->data_source->OnStart(DataSourceBase::StartArgs{});
      break;
    }
  }
}

// Called by the service of one of the backends.
void TracingMuxerImpl::StopDataSource(DataSourceInstanceID instance_id) {
  PERFETTO_DLOG("Stopping data source %" PRIu64, instance_id);
  PERFETTO_DCHECK_THREAD(thread_checker_);
  for (const auto& rds : data_sources_) {
    DataSourceStaticState& static_state = *rds.static_state;
    for (uint32_t i = 0; i < kMaxDataSourceInstances; i++) {
      if (!(static_state.valid_instances & (1 << i)))
        continue;

      auto* internal_state = static_state.instance(i);
      std::lock_guard<std::mutex> guard(internal_state->lock);

      if (internal_state->data_source_instance_id != instance_id)
        continue;

      // TODO: risk of deadlock if the DS does something clever and re-enters
      // from within OnStop.
      internal_state->data_source->OnStop(DataSourceBase::StopArgs{});
      internal_state->data_source->~DataSourceBase();
      static_state.valid_instances &= ~(1 << i);  // TODO compxcgh?
      return;
    }
  }
  PERFETTO_ELOG("Could not find data source to stop");
}

// Called both when a new data source is registered or when a new backend
// connects. In both cases we want to be sure we reflected the data source
// registrations on the backends.
void TracingMuxerImpl::UpdateDataSourcesOnAllBackends() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  for (const RegisteredDataSource& rds : data_sources_) {
    for (RegisteredBackend& backend : backends_) {
      // We cannot call RegisterDataSource on the backend before it connects.
      if (!backend.producer->connected_)
        continue;

      PERFETTO_DCHECK(rds.static_state->id > 0);
      if (backend.producer->registered_data_sources_.test(rds.static_state->id))
        continue;

      backend.producer->service_->RegisterDataSource(rds.descriptor);
      backend.producer->registered_data_sources_.set(rds.static_state->id);
    }
  }
}

void TracingMuxerImpl::StartTracingSession(
    TracingSessionGlobalID session_id,
    const std::shared_ptr<TraceConfig>& trace_config) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  auto* consumer = FindConsumer(session_id);

  if (!consumer)
    return;

  if (!consumer->connected_) {
    consumer->pending_config_ = trace_config;
    return;
  }

  consumer->service_->EnableTracing(*trace_config);
  // TODO implement support for the fast-triggering case.
}

void TracingMuxerImpl::StopTracingSession(TracingSessionGlobalID session_id) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto* consumer = FindConsumer(session_id);
  if (consumer)
    consumer->service_->DisableTracing();
}

TracingMuxerImpl::ConsumerImpl* TracingMuxerImpl::FindConsumer(
    TracingSessionGlobalID session_id) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  for (RegisteredBackend& backend : backends_) {
    for (auto& consumer : backend.consumers) {
      if (consumer->session_id_ == session_id)
        return consumer.get();
    }
  }
  return nullptr;
}

// Can be called from any thread.
std::unique_ptr<TraceWriterBase> TracingMuxerImpl::CreateTraceWriter(
    DataSourceState* data_source) {
  ProducerImpl* producer = GetBackend(data_source->backend_id)->producer.get();
  return producer->service_->CreateTraceWriter(data_source->buffer_id);
}

// Can be called from any thread.
TracingMuxerImpl::RegisteredBackend* TracingMuxerImpl::GetBackend(
    TracingBackendId id) {
  // It is fine to access |backends_| without a lock because the vector is only
  // initialized while constructing before any data source exists and never
  // touched afterwards.
  PERFETTO_CHECK(id > 0 && id <= backends_.size());
  return &backends_[id - 1];
}

// This is called from via the public API Tracing::CreateTracingSession.
// Can be called from any thread.
std::unique_ptr<TracingSession> TracingMuxerImpl::CreateTracingSession(
    const TracingSessionArgs& args) {
  auto backend_type_wanted = args.backend_type;
  TracingSessionGlobalID session_id = ++next_tracing_session_id_;

  task_runner_->PostTask([this, backend_type_wanted, session_id] {
    for (RegisteredBackend& backend : backends_) {
      if (backend_type_wanted && backend.type != backend_type_wanted)
        continue;

      backend.consumers.emplace_back(
          new ConsumerImpl(this, backend.id, session_id));
      auto& consumer = backend.consumers.back();
      consumer->Initialize(
          backend.backend->ConnectConsumer(consumer.get(), task_runner_.get()));
      return;
    }
    PERFETTO_ELOG("Cannot create tracing session, no tracing backend ready");
  });

  return std::unique_ptr<TracingSession>(
      new TracingSessionImpl(this, session_id, *args.trace_config));
}

void TracingMuxerImpl::InitializeInstance(const TracingInitArgs& args) {
  if (instance_)
    PERFETTO_FATAL("Tracing already initialized");
  instance_ = new TracingMuxerImpl(args);
}

TracingMuxer::~TracingMuxer() = default;

static_assert(std::is_same<internal::BufferId, BufferID>::value,
              "public's BufferId and tracing/core's BufferID diverged");

}  // namespace internal
}  // namespace perfetto
