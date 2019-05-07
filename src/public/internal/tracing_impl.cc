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
#include "perfetto/tracing/core/tracing_service.h"

// TODO thread checker, needs pimpl.

namespace perfetto {
namespace internal {

class TracingImpl::ProducerImpl : public Producer {
 public:
  explicit ProducerImpl(TracingImpl* tracing_impl)
      : tracing_impl_(tracing_impl) {}
  ~ProducerImpl() override = default;

  void Initialize(std::unique_ptr<ProducerEndpoint> endpoint);
  void RegisterDataSource(const DataSourceDescriptor&,
                          DataSourceFactory,
                          DataSourceStaticState*);

  // perfetto::Producer implementation.
  void OnConnect() override { tracing_impl_->OnProducerConnected(this); }
  void OnDisconnect() override { tracing_impl_->OnProducerDisconnected(this); }
  void OnTracingSetup() override;
  void SetupDataSource(DataSourceInstanceID, const DataSourceConfig&) override;
  void StartDataSource(DataSourceInstanceID, const DataSourceConfig&) override;
  void StopDataSource(DataSourceInstanceID) override;
  void Flush(FlushRequestID,
             const DataSourceInstanceID* data_source_ids,
             size_t num_data_sources) override;

  ProducerEndpoint* service() { return service_.get(); }

 private:
  bool connected_ = false;
  TracingImpl* const tracing_impl_;

  std::unique_ptr<ProducerEndpoint> service_;  // Keep before last.
  PERFETTO_THREAD_CHECKER(thread_checker_)     // Keep last
};

// static
TracingImpl* TracingImpl::instance_ = nullptr;

TracingTLS::~TracingTLS() = default;

TracingImpl::TracingImpl(const TracingInitArgs& args)
    : platform_(args.platform) {
  PERFETTO_CHECK(args.platform);

  if (args.backends & TracingInitArgs::Backends::kInProcess) {
    RegisteredBackend rb;
    rb.backend.reset(new SystemTracingBackend());
    rb.producer.reset(new ProducerImpl(this));
    rb.producer->Initialize(rb.backend->ConnectProducer(rb.producer.get()));
    backends_.emplace_back(std::move(rb));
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
  PERFETTO_DCHECK_THREAD(thread_checker_);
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

      static_assert(sizeof(static_state.instances[i]) >= sizeof(DSInstance),
                    "sessions[] size mismatch");
      auto* instance = new (&static_state.instances[i]) DSInstance{};

      {
        std::lock_guard<std::mutex> guard(instance->lock);
        static_assert(std::is_same<decltype(instance->data_source_instance_id),
                                   DataSourceInstanceID>::value,
                      "data_source_instance_id type mismatch");
        instance->data_source_instance_id = instance_id;
        instance->buffer_id =
            static_cast<internal::BufferId>(cfg.target_buffer());
        instance->data_source = rds.factory();
      }
      // TODO: does this need to be a comp-xcgh? Shouldn't be accessedd
      // cross-thread though.
      static_state.valid_instances |= (1 << i);

      instance->data_source->OnSetup(cfg);  // TODO: move to SetupDataSource.
      instance->data_source->OnStart();
      break;
    }
  }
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
    uint32_t session_id,
    uint32_t buffer_id) {
  (void)session_id;
  (void)buffer_id;
  PERFETTO_CHECK(false);
}

}  // namespace internal
}  // namespace perfetto
