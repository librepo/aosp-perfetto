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

#include "perfetto/public/internal/tracing_impl.h"

#include "perfetto/base/logging.h"
#include "perfetto/base/thread_checker.h"
#include "perfetto/public/data_source.h"
#include "perfetto/public/internal/data_source_internal.h"
#include "perfetto/public/internal/system_tracing_backend.h"
#include "perfetto/public/trace_writer_base.h"
#include "perfetto/public/tracing.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/producer.h"
#include "perfetto/tracing/core/trace_writer.h"
#include "perfetto/tracing/core/tracing_service.h"

// TODO thread checker, needs pimpl.

namespace perfetto {
namespace internal {

class TracingImpl::ProducerImpl : public Producer {
 public:
  ProducerImpl(TracingBackendId, TracingImpl*);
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
  TracingImpl* const tracing_impl_;

  std::unique_ptr<ProducerEndpoint> service_;  // Keep before last.
  PERFETTO_THREAD_CHECKER(thread_checker_)     // Keep last
};

TracingImpl::ProducerImpl::ProducerImpl(TracingBackendId backend_id,
                                        TracingImpl* tracing_impl)
    : backend_id_(backend_id), tracing_impl_(tracing_impl) {}
TracingImpl::ProducerImpl::~ProducerImpl() = default;

void TracingImpl::ProducerImpl::Initialize(
    std::unique_ptr<ProducerEndpoint> endpoint) {
  service_ = std::move(endpoint);
}

void TracingImpl::ProducerImpl::OnConnect() {
  tracing_impl_->OnProducerConnected(this);
}

void TracingImpl::ProducerImpl::OnDisconnect() {
  tracing_impl_->OnProducerDisconnected(this);
}

void TracingImpl::ProducerImpl::OnTracingSetup() {}

void TracingImpl::ProducerImpl::SetupDataSource(DataSourceInstanceID,
                                                const DataSourceConfig&) {}

void TracingImpl::ProducerImpl::StartDataSource(DataSourceInstanceID id,
                                                const DataSourceConfig& cfg) {
  tracing_impl_->OnDataSourceStartRequest(this, id, cfg);
}

void TracingImpl::ProducerImpl::StopDataSource(DataSourceInstanceID) {
  // tracing_impl_->OnDataSourceStartRequest(this, id, cfg);
  // TODO here
}

void TracingImpl::ProducerImpl::Flush(FlushRequestID,
                                      const DataSourceInstanceID*,
                                      size_t) {
  // TODO here.
}

/////////////////////////////////////

// static
TracingImpl* TracingImpl::instance_ = nullptr;

TracingImpl::TracingImpl(const TracingInitArgs& args)
    : platform_(args.platform) {
  PERFETTO_CHECK(args.platform);

  if (args.backends & TracingInitArgs::Backends::kSystem) {
    backends_.emplace_back();
    RegisteredBackend& rb = backends_.back();
    TracingBackendId backend_id = backends_.size();  // Id is one-based.
    rb.backend.reset(new SystemTracingBackend());
    rb.producer.reset(new ProducerImpl(backend_id, this));

    // TODO here there's something wrong thread-wise. Might need to pass the
    // task runner.
    rb.producer->Initialize(rb.backend->ConnectProducer(rb.producer.get()));
  } else {
    PERFETTO_FATAL("TODO only kSystem supported");
  }
}

void TracingImpl::OnProducerConnected(ProducerImpl* producer) {
  PERFETTO_DLOG("Producer connected");
  // PERFETTO_DCHECK_THREAD(thread_checker_);
  for (RegisteredBackend& backend : backends_) {
    if (backend.producer.get() != producer)
      continue;
    PERFETTO_DCHECK(!backend.connected);
    backend.connected = true;
    UpdateDataSourcesOnAllBackends();
    return;
  }
}

void TracingImpl::OnProducerDisconnected(ProducerImpl* producer) {
  if (producer)
    PERFETTO_FATAL("OnProducerDisconnected not implemented");
}

bool TracingImpl::RegisterDataSource(const DataSourceDescriptor& descriptor,
                                     DataSourceFactory factory,
                                     DataSourceStaticState* static_state) {
  // PERFETTO_DCHECK_THREAD(thread_checker_);
  static uint32_t last_id = 0;
  if (last_id >= kMaxDataSources) {
    PERFETTO_DLOG(
        "RegisterDataSource failed: too many data sources already registered");
    return false;
  }
  static_state->id = ++last_id;

  RegisteredDataSource rds{};
  rds.descriptor.reset(new DataSourceDescriptor(descriptor));
  rds.factory = factory;
  rds.static_state = static_state;
  registered_data_sources_.emplace_back(std::move(rds));
  UpdateDataSourcesOnAllBackends();
  return true;
}

// Called by the service of one of the backends.
void TracingImpl::OnDataSourceStartRequest(ProducerImpl* producer,
                                           DataSourceInstanceID instance_id,
                                           const DataSourceConfig& cfg) {
  // PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_LOG("Starting data source %" PRIu64 " %s", instance_id,
               cfg.name().c_str());

  for (const auto& rds : registered_data_sources_) {
    if (rds.descriptor->name() != cfg.name())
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
        internal_state->backend_id = producer->backend_id();
        internal_state->data_source_instance_id = instance_id;
        internal_state->buffer_id =
            static_cast<internal::BufferId>(cfg.target_buffer());
        internal_state->data_source = rds.factory();
      }
      // TODO: does this need to be a comp-xcgh? Shouldn't be accessedd
      // cross-thread though.
      static_state.valid_instances |= (1 << i);

      internal_state->data_source->OnSetup(
          cfg);  // TODO: move to SetupDataSource.
      internal_state->data_source->OnStart();
      break;
    }
  }
}

// Called by the service of one of the backends.
void TracingImpl::OnDataSourceStopRequest(ProducerImpl*,
                                          DataSourceInstanceID instance_id) {
  // PERFETTO_DCHECK_THREAD(thread_checker_);

  PERFETTO_LOG("Stopping data source %" PRIu64, instance_id);
  for (const auto& rds : registered_data_sources_) {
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
      internal_state->data_source->OnStop();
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
void TracingImpl::UpdateDataSourcesOnAllBackends() {
  for (const RegisteredDataSource& rds : registered_data_sources_) {
    for (RegisteredBackend& backend : backends_) {
      // We cannot call RegisterDataSource on the backend before it connects.
      if (!backend.connected)
        continue;

      PERFETTO_DCHECK(rds.static_state->id > 0);
      if (backend.registered_data_sources.test(rds.static_state->id))
        continue;

      backend.producer->service()->RegisterDataSource(*rds.descriptor);
      backend.registered_data_sources.set(rds.static_state->id);
    }
  }
}

std::unique_ptr<TraceWriterBase> TracingImpl::CreateTraceWriter(
    DataSourceState* ds_state) {
  ProducerImpl* producer = GetBackend(ds_state->backend_id)->producer.get();
  return producer->service()->CreateTraceWriter(ds_state->buffer_id);
}

TracingImpl::RegisteredBackend* TracingImpl::GetBackend(TracingBackendId id) {
  PERFETTO_CHECK(id > 0 && id <= backends_.size());
  return &backends_[id - 1];
}

void TracingImpl::Initialize(const TracingInitArgs& args) {
  if (instance_)
    PERFETTO_FATAL("Tracing already initialized");
  instance_ = new TracingImpl(args);
}

}  // namespace internal
}  // namespace perfetto
