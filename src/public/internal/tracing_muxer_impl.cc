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
#include "perfetto/tracing/core/producer.h"
#include "perfetto/tracing/core/trace_writer.h"
#include "perfetto/tracing/core/tracing_service.h"
#include "src/public/internal/system_tracing_backend.h"

namespace perfetto {
namespace internal {


// For each TracingBackend we create and register one instance of this class.
// This is to get start/stop notifications from the various services (one per
// backend) and route them to the registered data sources via TracingMuxerImpl.
// One ProducerImpl == one backend == one tracing service.
// We need this class to disambiguate callbacks coming from different services,
// we can't have TracingImpl directly implementing the Producer interface
// because the virtual methods don't allow disambiguation of the service.
class TracingMuxerImpl::ProducerImpl : public Producer {
 public:
  ProducerImpl(TracingBackendId, TracingMuxerImpl*);
  ~ProducerImpl() override;

  void Initialize(std::unique_ptr<ProducerEndpoint> endpoint);
  void RegisterDataSource(const DataSourceDescriptor&,
                          DataSourceFactory,
                          DataSourceStaticState*);

  // perfetto::Producer implementation.
  void OnConnect() override;
  void OnDisconnect() override;
  void OnTracingSetup() override;
  void SetupDataSource(DataSourceInstanceID, const DataSourceConfig&) override;
  void StartDataSource(DataSourceInstanceID, const DataSourceConfig&) override;
  void StopDataSource(DataSourceInstanceID) override;
  void Flush(FlushRequestID,
             const DataSourceInstanceID* data_source_ids,
             size_t num_data_sources) override;

  TracingBackendId backend_id() { return backend_id_; }
  ProducerEndpoint* service() { return service_.get(); }

 private:
  bool connected_ = false;
  TracingBackendId const backend_id_;
  TracingMuxerImpl* const tracing_impl_;

  std::unique_ptr<ProducerEndpoint> service_;  // Keep before last.
  PERFETTO_THREAD_CHECKER(thread_checker_)     // Keep last
};

TracingMuxerImpl::ProducerImpl::ProducerImpl(TracingBackendId backend_id,
                                             TracingMuxerImpl* tracing_impl)
    : backend_id_(backend_id), tracing_impl_(tracing_impl) {}
TracingMuxerImpl::ProducerImpl::~ProducerImpl() = default;

void TracingMuxerImpl::ProducerImpl::Initialize(
    std::unique_ptr<ProducerEndpoint> endpoint) {
  service_ = std::move(endpoint);
}

void TracingMuxerImpl::ProducerImpl::OnConnect() {
  tracing_impl_->OnProducerConnected(backend_id_);
}

void TracingMuxerImpl::ProducerImpl::OnDisconnect() {
  tracing_impl_->OnProducerDisconnected(backend_id_);
}

void TracingMuxerImpl::ProducerImpl::OnTracingSetup() {}

void TracingMuxerImpl::ProducerImpl::SetupDataSource(DataSourceInstanceID,
                                                     const DataSourceConfig&) {}

void TracingMuxerImpl::ProducerImpl::StartDataSource(
    DataSourceInstanceID id,
    const DataSourceConfig& cfg) {
  tracing_impl_->OnDataSourceStartRequest(backend_id_, id, cfg);
}

void TracingMuxerImpl::ProducerImpl::StopDataSource(DataSourceInstanceID id) {
  tracing_impl_->OnDataSourceStopRequest(id);
}

void TracingMuxerImpl::ProducerImpl::Flush(FlushRequestID,
                                           const DataSourceInstanceID*,
                                           size_t) {
  // TODO plumb flush.
}
// End of ProducerImpl inner-class definition.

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

  if (args.backends & TracingInitArgs::Backends::kSystem) {
    // Run the initializer on our own thread.
    task_runner_->PostTask([this] {
      PERFETTO_DCHECK_THREAD(thread_checker_);
      backends_.emplace_back();
      RegisteredBackend& rb = backends_.back();
      TracingBackendId backend_id = backends_.size();  // Id is one-based.
      rb.backend.reset(new SystemTracingBackend());
      rb.producer.reset(new ProducerImpl(backend_id, this));

      // TODO here there's something wrong thread-wise. Might need to pass the
      // task runner.
      rb.producer->Initialize(rb.backend->ConnectProducer(
          rb.producer.get(), task_runner_.get()));
    });
    return;
  }

  PERFETTO_FATAL("TODO only kSystem mode is implemented right now");
}

void TracingMuxerImpl::OnProducerConnected(TracingBackendId backend_id) {
  PERFETTO_DLOG("Producer connected");
  PERFETTO_DCHECK_THREAD(thread_checker_);
  auto* backend = GetBackend(backend_id);
  PERFETTO_DCHECK(!backend->connected);
  backend->connected = true;
  UpdateDataSourcesOnAllBackends();
}

void TracingMuxerImpl::OnProducerDisconnected(TracingBackendId backend_id) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (backend_id)
    PERFETTO_FATAL("OnProducerDisconnected not implemented");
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

  task_runner_->PostTask(
      [this, descriptor, factory, static_state] {
        RegisteredDataSource rds{};
        rds.descriptor = descriptor;
        rds.factory = factory;
        rds.static_state = static_state;
        data_sources_.emplace_back(std::move(rds));
        UpdateDataSourcesOnAllBackends();
      });
  return true;
}

// Called by the service of one of the backends.
void TracingMuxerImpl::OnDataSourceStartRequest(
    TracingBackendId backend_id,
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
void TracingMuxerImpl::OnDataSourceStopRequest(
    DataSourceInstanceID instance_id) {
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
      if (!backend.connected)
        continue;

      PERFETTO_DCHECK(rds.static_state->id > 0);
      if (backend.registered_data_sources.test(rds.static_state->id))
        continue;

      backend.producer->service()->RegisterDataSource(rds.descriptor);
      backend.registered_data_sources.set(rds.static_state->id);
    }
  }
}

std::unique_ptr<TraceWriterBase> TracingMuxerImpl::CreateTraceWriter(
    DataSourceState* ds_state) {
  // Can be called from arbitrary threads.
  ProducerImpl* producer = GetBackend(ds_state->backend_id)->producer.get();
  return producer->service()->CreateTraceWriter(ds_state->buffer_id);
}

TracingMuxerImpl::RegisteredBackend* TracingMuxerImpl::GetBackend(
    TracingBackendId id) {
  // TODO CreateTraceWriter violates this.
  // PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_CHECK(id > 0 && id <= backends_.size());
  return &backends_[id - 1];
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
