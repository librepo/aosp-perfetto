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

#include "perfetto/public/data_source.h"

#include <inttypes.h>

#include "perfetto/base/logging.h"
#include "perfetto/base/thread_checker.h"
#include "perfetto/base/thread_task_runner.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/producer.h"
#include "perfetto/tracing/core/trace_writer.h"
#include "perfetto/tracing/core/tracing_service.h"
#include "perfetto/tracing/ipc/producer_ipc_client.h"
#include "src/tracing/ipc/default_socket.h"

namespace perfetto {

namespace {

using internal::DataSourceThreadLocalState;
using internal::DataSourceStaticState;
using internal::DataSourceFactory;
using internal::DataSourceState;

using ProducerEndpoint = TracingService::ProducerEndpoint;

constexpr auto kMaxDataSources = internal::kMaxDataSources;
constexpr auto kMaxDataSourceInstances = internal::kMaxDataSourceInstances;

Context* g_context = nullptr;

// ----------------------------------------------------------------------------
// System-Producer implementation
// ----------------------------------------------------------------------------

struct RegisteredDataSource {
  DataSourceDescriptor descriptor;
  DataSourceFactory factory;
  DataSourceStaticState* static_state_;
};

class ProducerImpl : public Producer {
 public:
  ~ProducerImpl() override = default;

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

  ProducerEndpoint* endpoint() { return endpoint_.get(); }

 private:
  bool connected_ = false;
  std::vector<RegisteredDataSource> registered_data_sources_;
  std::vector<DataSourceDescriptor> queued_registrations_;
  std::unique_ptr<ProducerEndpoint> endpoint_;
  PERFETTO_THREAD_CHECKER(thread_checker_)
};

void ProducerImpl::Initialize(std::unique_ptr<ProducerEndpoint> endpoint) {
  endpoint_ = std::move(endpoint);
}

void ProducerImpl::RegisterDataSource(const DataSourceDescriptor& dsd,
                                      DataSourceFactory factory,
                                      DataSourceStaticState* static_state) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  registered_data_sources_.emplace_back(
      RegisteredDataSource{dsd, factory, static_state});
  if (connected_) {
    endpoint_->RegisterDataSource(dsd);
  } else {
    queued_registrations_.push_back(dsd);
  }
}

void ProducerImpl::OnConnect() {
  PERFETTO_DLOG("Producer connected");
  PERFETTO_DCHECK_THREAD(thread_checker_);
  connected_ = true;
  for (auto& dsd : queued_registrations_)
    endpoint_->RegisterDataSource(dsd);
  queued_registrations_.clear();
}

void ProducerImpl::OnDisconnect() {
  PERFETTO_DLOG("Producer disconnected");
  PERFETTO_DCHECK_THREAD(thread_checker_);
  connected_ = false;
  // TODO not sure how to handle teardown. We have the usual problem of not
  // being able to tear down SMB and arbiter, because TraceWriter(s) may hold
  // onto them.
}

void ProducerImpl::OnTracingSetup() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
}

void ProducerImpl::SetupDataSource(DataSourceInstanceID,
                                   const DataSourceConfig&) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
}

void ProducerImpl::StartDataSource(DataSourceInstanceID instance_id,
                                   const DataSourceConfig& cfg) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_LOG("Starting data source %" PRIu64 " %s", instance_id,
               cfg.name().c_str());

  for (const auto& rds : registered_data_sources_) {
    if (rds.descriptor.name() != cfg.name())
      continue;

    DataSourceStaticState& static_state = *rds.static_state_;
    for (uint32_t i = 0; i < kMaxDataSourceInstances; i++) {
      if (static_state.valid_instances & (1 << i))
        continue;

      static_assert(sizeof(static_state.sessions[i]) >= sizeof(DataSourceState),
                    "sessions[] size mismatch");
      auto* session = new (&static_state.sessions[i]) DataSourceState{};

      {
        std::lock_guard<std::mutex> guard(session->lock);
        static_assert(std::is_same<decltype(session->data_source_instance_id),
                                   DataSourceInstanceID>::value,
                      "data_source_instance_id type mismatch");
        session->data_source_instance_id = instance_id;
        session->buffer_id =
            static_cast<internal::BufferId>(cfg.target_buffer());
        session->data_source = rds.factory();
      }
      // TODO: does this need to be a comp-xcgh? Shouldn't be accessedd
      // cross-thread though.
      static_state.valid_instances |= (1 << i);

      session->data_source->OnSetup(cfg);  // TODO: move to SetupDataSource.
      session->data_source->OnStart();
      break;
    }
  }
}

// TODO add thread checker to producerimpl.
void ProducerImpl::StopDataSource(DataSourceInstanceID instance_id) {
  PERFETTO_DCHECK_THREAD(thread_checker_);

  PERFETTO_LOG("Stopping data source %" PRIu64, instance_id);
  // TODO: this could be optimized if we add a map<iid, session> but not sure
  // it's worth it.
  for (const auto& rds : registered_data_sources_) {
    DataSourceStaticState& static_state = *rds.static_state_;
    for (uint32_t i = 0; i < kMaxDataSourceInstances; i++) {
      if (!(static_state.valid_instances & (1 << i)))
        continue;

      auto* session = static_state.session(i);
      std::lock_guard<std::mutex> guard(session->lock);

      if (session->data_source_instance_id != instance_id)
        continue;

      // TODO: risk of deadlock if the DS does something clever and re-enters
      // from within OnStop.
      session->data_source->OnStop();
      session->data_source->~DataSourceBase();
      static_state.valid_instances &= ~(1 << i);  // TODO compxcgh?
      return;
    }
  }
  PERFETTO_ELOG("Could not find data source to stop");
}

void ProducerImpl::Flush(FlushRequestID, const DataSourceInstanceID*, size_t) {
  // TODO: we can't really do this, have to rely on the service-side scraping.
  // Figure out how to enable that.
  PERFETTO_DCHECK_THREAD(thread_checker_);
}

}  // namespace

// ----------------------------------------------------------------------------
// Context implementation
// ----------------------------------------------------------------------------

namespace {

class SystemContext : public Context {
 public:
  SystemContext();
  ~SystemContext() override = default;
  void RegisterDataSourceInternal(const DataSourceDescriptor&,
                                  DataSourceFactory,
                                  DataSourceStaticState*) override;
  DataSourceThreadLocalState* GetDataSourceTLS(
      uint32_t data_source_id) override;

  std::unique_ptr<TraceWriterBase> CreateTraceWriter(
      internal::BufferId) override;

 private:
  base::ThreadTaskRunner thread_task_runner_;
  std::unique_ptr<ProducerImpl> producer_;
};

SystemContext::SystemContext()
    : thread_task_runner_(base::ThreadTaskRunner::CreateAndStart()) {
  thread_task_runner_.get()->PostTask([this] {
    producer_.reset(new ProducerImpl());
    auto endpoint = ProducerIPCClient::Connect(
        GetProducerSocket(), producer_.get(), "TODO read proc cmdline",
        thread_task_runner_.get());
    PERFETTO_CHECK(endpoint);  // TODO think what to do here.
    producer_->Initialize(std::move(endpoint));
  });
}

void SystemContext::RegisterDataSourceInternal(
    const DataSourceDescriptor& dsd,
    DataSourceFactory factory_method,
    DataSourceStaticState* static_state) {
  // TODO locking, might be called from different threads.
  static uint32_t last_id = 0;
  static_state->id = ++last_id;
  PERFETTO_CHECK(static_state->id < kMaxDataSources);

  thread_task_runner_.get()->PostTask(
      [this, dsd, factory_method, static_state] {
        producer_->RegisterDataSource(dsd, factory_method, static_state);
      });
}

DataSourceThreadLocalState* SystemContext::GetDataSourceTLS(
    uint32_t data_source_id) {
// In Chrome this should be implemented using Chrome's base::ThreadLocalStorage.
// TODO: not sure about v8 and other embedders, can we rely on c++11
// thread_local with non-POD objects. How is it implemented on Windows?
// The alternative is to rely on at-exit dtors? We need some sort of
// garbage-collection when we try to create new ones.

// TODO: what happens if the service is destroyed before the thread-local
// TraceWriter(s). If that happens they'll try to commit on a freed object.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wexit-time-destructors"
  thread_local std::array<DataSourceThreadLocalState, kMaxDataSources> tls{};
#pragma GCC diagnostic pop

  PERFETTO_CHECK(data_source_id > 0 && data_source_id < kMaxDataSources);
  return &tls[data_source_id];
}

std::unique_ptr<TraceWriterBase> SystemContext::CreateTraceWriter(
    internal::BufferId buffer_id) {
  return std::unique_ptr<TraceWriterBase>(
      producer_->endpoint()->CreateTraceWriter(buffer_id).release());
}

}  // namespace

Context::Context() = default;
Context::~Context() = default;

// static
Context* Context::Get() {
  PERFETTO_CHECK(g_context);
  return g_context;
};

// static
void Context::Initialize(const Context::InitArgs& args) {
  PERFETTO_CHECK(!g_context);

  if (args.mode == Context::InitArgs::Mode::kSystem) {
    g_context = new SystemContext();
    return;
  }

  // TODO: try to implement the in-process one.
  PERFETTO_FATAL("Only kSystem context implemented for now");
}

DataSourceBase::~DataSourceBase() = default;

}  // namespace perfetto
