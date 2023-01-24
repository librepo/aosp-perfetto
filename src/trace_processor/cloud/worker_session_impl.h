/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_WORKER_SESSION_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_WORKER_SESSION_IMPL_H_

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "src/trace_processor/cloud/trace_processor_rpc_handler.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class WorkerSessionImpl : public Session {
 public:
  WorkerSessionImpl(base::ThreadPool*, std::unique_ptr<Environment>);

  base::Future<base::Status> SetTraces(
      const std::vector<std::string>&) override;
  base::Stream<base::StatusOr<RpcResponse>> TraceProcessorRpc(
      const uint8_t* data,
      uint32_t size) override;

 private:
  base::ThreadPool* thread_pool_;
  std::unique_ptr<Environment> env_ = nullptr;

  using HandlerUniquePtr = std::unique_ptr<TraceProcessorRpcHandler>;
  base::FlatHashMap<std::string, HandlerUniquePtr> tp_handlers_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_WORKER_SESSION_IMPL_H_
