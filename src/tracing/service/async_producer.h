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

#ifndef SRC_TRACING_SERVICE_ASYNC_PRODUCER_H_
#define SRC_TRACING_SERVICE_ASYNC_PRODUCER_H_

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/async.h"
#include "perfetto/ext/base/promise.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/ext/tracing/core/client_identity.h"
// #include "perfetto/ext/tracing/core/commit_data_request.h"
// #include "perfetto/ext/tracing/core/observable_events.h"
#include "perfetto/ext/tracing/core/shared_memory_abi.h"
// #include "perfetto/ext/tracing/core/trace_stats.h"
#include "perfetto/ext/tracing/core/tracing_service.h"
// #include "perfetto/tracing/core/data_source_config.h"
// #include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/forward_decls.h"
// #include "perfetto/tracing/core/trace_config.h"
// #include "src/android_stats/perfetto_atoms.h"
// #include "src/tracing/core/id_allocator.h"
#include "src/tracing/service/async_messages.h"

namespace perfetto {

class SharedMemoryArbiterImpl;

struct AsyncProducerAttrs : public base::AsyncTaskReadonlyAttrs {
  AsyncProducerAttrs(ProducerID _id,
                     ClientIdentity _cli,
                     std::string _name,
                     std::string _sdk_version)
      : id(_id),
        client_identity(std::move(_cli)),
        name(std::move(_name)),
        sdk_version(std::move(_sdk_version)) {}
  ~AsyncProducerAttrs() override;

  const ProducerID id;
  const ClientIdentity client_identity;
  const std::string name;
  const std::string sdk_version;
};

// This class acts as a bridge between the async message-passing system that we
// use to model TracingServiceImpl and our IPC system.
// Ths is the moral equivalent of what TracingServiceImpl::ProducerEndpointImpl
// used to be.
class AsyncProducer : public TracingService::ProducerEndpoint,
                      public base::AsyncTask<AsyncProducer,
                                             M_SvcPrd_Disconnected,
                                             AsyncProducerAttrs> {
 public:
  AsyncProducer(base::AsyncHandle<TracingServiceImplV2>,
                Producer*,
                bool in_process,
                bool smb_scraping_enabled,
                std::shared_ptr<SharedMemory::Factory>);

  // This is called by the IPC layer on disconnection, as it's the one that
  // owns the unique_ptr to keep us alive.
  ~AsyncProducer() override;

  // Async message handlers.
  void On(M_Prd_OnConnect);
  void On(M_Prd_SetupProducerProvidedShm);
  void On(M_Prd_SetupDataSource);
  void On(M_Prd_StartDataSource);
  void On(M_Prd_StopDataSource);
  void On(M_Prd_ClearIncrementalState);

  // TracingService::ProducerEndpoint implementation.
  void Disconnect() override;
  void RegisterDataSource(const DataSourceDescriptor&) override;
  void UpdateDataSource(const DataSourceDescriptor&) override;
  void UnregisterDataSource(const std::string& name) override;
  void RegisterTraceWriter(uint32_t writer_id, uint32_t target_buffer) override;
  void UnregisterTraceWriter(uint32_t writer_id) override;
  void CommitData(const CommitDataRequest&, CommitDataCallback) override;
  std::unique_ptr<TraceWriter> CreateTraceWriter(
      BufferID,
      BufferExhaustedPolicy) override;
  SharedMemoryArbiter* MaybeSharedMemoryArbiter() override;
  bool IsShmemProvidedByProducer() const override;
  void NotifyFlushComplete(FlushRequestID) override;
  void NotifyDataSourceStarted(DataSourceInstanceID) override;
  void NotifyDataSourceStopped(DataSourceInstanceID) override;
  SharedMemory* shared_memory() const override;
  size_t shared_buffer_page_size_kb() const override;
  void ActivateTriggers(const std::vector<std::string>&) override;
  void Sync(std::function<void()> callback) override;

  void SetupServiceInitiatedSharedMemory(const TraceConfig::ProducerConfig&);
  void SetupSharedMemory(std::unique_ptr<SharedMemory>,
                         size_t page_size_bytes,
                         bool provided_by_producer);

 private:
  AsyncProducer(const AsyncProducer&) = delete;
  AsyncProducer& operator=(const AsyncProducer&) = delete;

  void ResolvePendingStop(DataSourceInstanceID id, bool acked);
  void ScrapeSharedMemoryBuffers(bool scrape_all_buffers, BufferID*, size_t);

  std::optional<BufferID> buffer_id_for_writer(WriterID writer_id) const {
    const auto x = writers_.find(writer_id);
    return (x != writers_.end()) ? std::make_optional(x->second) : std::nullopt;
  }

  Producer* producer_ipc_;
  std::shared_ptr<SharedMemory::Factory> shm_factory_;
  std::unique_ptr<SharedMemory> shared_memory_;
  size_t shared_buffer_page_size_kb_ = 0;
  SharedMemoryABI shmem_abi_;
  size_t shmem_size_hint_bytes_ = 0;
  size_t shmem_page_size_hint_bytes_ = 0;  // TODO check who fills this
  bool is_shmem_provided_by_producer_ = false;
  bool in_process_;
  bool smb_scraping_enabled_;  // TODO who fills this?
  base::AsyncHandle<TracingServiceImplV2> tracing_svc_;

  // M_Prd_StopDataSource::Handle is the AsyncMessageWithReply handle for the
  // stop data source request that DataSourceInstance::Stop() sends us.
  std::map<DataSourceInstanceID, base::Promise<void>> pending_stop_acks_;

  // Set of the global target_buffer IDs that the producer is configured to
  // write into in any active tracing session.
  std::set<BufferID> allowed_target_buffers_;

  // Maps registered TraceWriter IDs to their target buffers as registered by
  // the producer. Note that producers aren't required to register their
  // writers, so we may see commits of chunks with WriterIDs that aren't
  // contained in this map. However, if a producer does register a writer, the
  // service will prevent the writer from writing into any other buffer than
  // the one associated with it here. The BufferIDs stored in this map are
  // untrusted, so need to be verified against |allowed_target_buffers_|
  // before use.
  std::map<WriterID, BufferID> writers_;

  // This is used only in in-process configurations.
  // SharedMemoryArbiterImpl methods themselves are thread-safe.
  std::unique_ptr<SharedMemoryArbiterImpl> inproc_shmem_arbiter_;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_ASYNC_PRODUCER_H_
