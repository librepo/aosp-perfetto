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

#ifndef SRC_BIGTRACE_ORCHESTRATOR_ORCHESTRATOR_IMPL_H_
#define SRC_BIGTRACE_ORCHESTRATOR_ORCHESTRATOR_IMPL_H_

#include <grpcpp/client_context.h>
#include <memory>
#include <mutex>
#include <optional>
#include "perfetto/ext/base/threading/thread_pool.h"
#include "protos/perfetto/bigtrace/orchestrator.grpc.pb.h"
#include "protos/perfetto/bigtrace/worker.grpc.pb.h"

namespace perfetto::bigtrace {
namespace {
const uint64_t kMaxQueryConcurrency = 1;
}  // namespace

class OrchestratorImpl final : public protos::BigtraceOrchestrator::Service {
 public:
  explicit OrchestratorImpl(std::unique_ptr<protos::BigtraceWorker::Stub> stub,
                            uint32_t max_query_concurrency);

  grpc::Status Query(
      grpc::ServerContext*,
      const protos::BigtraceQueryArgs* args,
      grpc::ServerWriter<protos::BigtraceQueryResponse>* writer) override;

 private:
  std::unique_ptr<protos::BigtraceWorker::Stub> stub_;
  std::unique_ptr<base::ThreadPool> pool_;
  uint32_t max_query_concurrency_ = kMaxQueryConcurrency;
  std::atomic<uint32_t> query_count_ = 0;
};

class TraceAddressPool {
 public:
  explicit TraceAddressPool(const std::vector<std::string>& trace_addresses);
  std::optional<std::string> Pop();
  void MarkCancelled(std::string trace_address);
  uint32_t RemainingCount();

 private:
  std::vector<std::string> trace_addresses_;
  std::mutex trace_addresses_lock_;
  uint32_t running_queries_ = 0;
};

struct ContextThread {
  explicit ContextThread(std::function<void(ContextThread*)> fn)
      : thread(fn, this) {}
  std::unique_ptr<grpc::ClientContext> client_context;
  std::thread thread;
  std::atomic<bool> is_thread_cancelled = false;
  std::mutex mutex;
};

class ResizableTaskPool {
 public:
  explicit ResizableTaskPool(std::function<void(ContextThread*)> fn);
  void Resize(uint32_t new_size);
  void CancelAll();
  void JoinAll();

 private:
  std::function<void(ContextThread*)> fn_;
  std::vector<std::unique_ptr<ContextThread>> context_threads_;
};

}  // namespace perfetto::bigtrace

#endif  // SRC_BIGTRACE_ORCHESTRATOR_ORCHESTRATOR_IMPL_H_
