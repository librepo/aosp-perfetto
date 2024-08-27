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

#ifndef SRC_TRACING_SERVICE_TRACING_SERVICE_IMPL_V2_H_
#define SRC_TRACING_SERVICE_TRACING_SERVICE_IMPL_V2_H_

#include <list>
#include <map>
#include <memory>

#include "perfetto/base/flat_set.h"
#include "perfetto/ext/base/async.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/tracing/core/trace_writer.h"
#include "perfetto/ext/tracing/core/tracing_service.h"
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "src/tracing/service/async_messages.h"
#include "src/tracing/service/service_constants.h"
#include "src/tracing/core/id_allocator.h"

namespace perfetto {

namespace base {
class Uuid;
}

class AsyncProducer;
class AsyncTracingSession;
class DataSourceInstance;
enum class PerfettoStatsdAtom;
enum class PerfettoTriggerAtom;

// The tracing service business logic.
class TracingServiceImplV2 : public TracingService,
                             public base::AsyncTask<TracingServiceImplV2> {
 public:
  static constexpr size_t kMaxShmSize = 32 * 1024 * 1024ul;

  explicit TracingServiceImplV2(std::unique_ptr<SharedMemory::Factory>,
                                base::TaskRunner*,
                                InitOpts = {});
  ~TracingServiceImplV2() override;

  using Result = base::AsyncMessageBase;  // not used, Service is long lived.

  // Service implementation.
  std::unique_ptr<TracingService::ProducerEndpoint> ConnectProducer(
      Producer*,
      const ClientIdentity& client_identity,
      const std::string& producer_name,
      size_t shared_memory_size_hint_bytes = 0,
      bool in_process = false,
      ProducerSMBScrapingMode smb_scraping_mode =
          ProducerSMBScrapingMode::kDefault,
      size_t shared_memory_page_size_hint_bytes = 0,
      std::unique_ptr<SharedMemory> shm = nullptr,
      const std::string& sdk_version = {}) override;

  std::unique_ptr<TracingService::ConsumerEndpoint> ConnectConsumer(
      Consumer*,
      uid_t) override;

  std::unique_ptr<RelayEndpoint> ConnectRelayClient(RelayClientID) override;

  // Async message handlers.
  void On(M_SvcCns_CreateTracingSession);
  void On(M_SvcCns_QueryServiceState);
  void On(M_SvcPrd_Disconnected);
  void On(M_SvcPrd_CopyProducerPageIntoLogBuffer);
  void On(M_SvcPrd_RegisterDataSource);
  void On(M_SvcPrd_UpdateDataSource);
  void On(M_SvcPrd_UnregisterDataSource);
  void On(M_SvcPrd_ActivateTriggers);
  void On(M_SvcPrd_NotifyFlushDoneForProducer);

 private:
  struct RegisteredDataSource {
    base::AsyncHandle<AsyncProducer> producer;
    DataSourceDescriptor descriptor;
  };

  void UnregisterDataSource(const base::AsyncHandle<AsyncProducer>&,
                            const std::string& ds_name);

  // Returns the next available ProducerID that is not in |producers_|.
  ProducerID GetNextProducerID();

  void MaybeLogUploadEvent(const TraceConfig&,
                           const base::Uuid&,
                           PerfettoStatsdAtom atom,
                           const std::string& trigger_name = "");
  void MaybeLogTriggerEvent(const TraceConfig&,
                            PerfettoTriggerAtom atom,
                            const std::string& trigger_name);

  base::TaskRunner* const task_runner_;
  const InitOpts init_opts_;
  ProducerID last_producer_id_ = 0;
  TracingSessionID last_tracing_session_id_ = 0;
  std::shared_ptr<DataSourceInstanceID> last_data_source_instance_id_;
  std::shared_ptr<SharedMemory::Factory> shm_factory_;
  std::map<base::AsyncHandle<AsyncProducer>, ProducerID> producers_;
  std::list<AsyncTracingSession> sessions_;
  std::map<std::string, int64_t> session_to_last_trace_s_;
  std::multimap<std::string /*name*/, RegisteredDataSource> data_sources_;
  uint32_t min_write_period_ms_ = 100;       // Overridable for testing.
  int64_t trigger_window_ns_ = svc_const::kOneDayInNs;  // Overridable for testing.

  // Buffer IDs are global across all consumers (because a Producer can produce
  // data for more than one trace session, hence more than one consumer).
  IdAllocator<BufferID> buffer_ids_;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_TRACING_SERVICE_IMPL_V2_H_
