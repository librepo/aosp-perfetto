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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_TASK_RUNNER_RPC_HANDLER_H_
#define SRC_TRACE_PROCESSOR_CLOUD_TASK_RUNNER_RPC_HANDLER_H_

#include <atomic>
#include <memory>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/waitable_event.h"
#include "src/trace_processor/cloud/trace_processor_rpc_handler.h"
#include "src/trace_processor/rpc/rpc.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TaskRunnerRpcHandler : public TraceProcessorRpcHandler {
 public:
  TaskRunnerRpcHandler(std::string trace_path, base::TaskRunner*);
  ~TaskRunnerRpcHandler() override;

  base::Stream<RpcResponse> TraceProcessorRpc(const uint8_t* data,
                                              uint32_t size) override;

 private:
  class Request {
   public:
    Request(Rpc* rpc, base::ScopedPlatformHandle, std::vector<uint8_t>);
    void ExecuteOnTaskRunnerThread();
    void CancelAndWaitForCompletion();

   private:
    void OnRpcResponse(const void*, uint32_t);

    Rpc* rpc_;
    base::ScopedPlatformHandle response_write_handle_;
    std::vector<uint8_t> serialized_request_;
    std::atomic<bool> ignore_future_responses_ = false;
    base::WaitableEvent done_;
  };

  void CancelAndWaitForRequestCompletion();

  base::TaskRunner* task_runner_ = nullptr;
  std::unique_ptr<Rpc> rpc_;
  std::weak_ptr<Request> request_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_TASK_RUNNER_RPC_HANDLER_H_
