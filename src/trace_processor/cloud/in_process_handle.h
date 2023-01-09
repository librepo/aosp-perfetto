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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_IN_PROCESS_HANDLE_H_
#define SRC_TRACE_PROCESSOR_CLOUD_IN_PROCESS_HANDLE_H_

#include <functional>
#include <memory>
#include <thread>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "protos/perfetto/trace_processor/trace_processor.gen.h"
#include "src/trace_processor/cloud/trace_processor_handle.h"
#include "src/trace_processor/rpc/rpc.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class InProcessHandle : public TraceProcessorHandle {
 public:
  explicit InProcessHandle(base::TaskRunner*,
                           Environment* env,
                           std::string trace_path,
                           Callback*);
  ~InProcessHandle() override;

  void ProcessRequest(const protos::gen::TraceProcessorRpc&) override;
  void CancelRunningRpc() override;

 private:
  class RpcProcessor {
   public:
    RpcProcessor(std::string trace_path,
                 std::unique_ptr<TraceProcessor> rpc,
                 Callback*);

    void Run();
    void Quit();

    void ProcessRequest(const protos::gen::TraceProcessorRpc&);
    void CancelRunningRpc();

   private:
    void OnRpcResponse(const void*, size_t);

    base::UnixTaskRunner task_runner_;
    std::string trace_path_;
    Rpc rpc_;
    Callback* callback_ = nullptr;
    protozero::ProtoRingBuffer response_buf_;
    std::atomic<bool> cancel_running_rpc_;
    bool early_terminal_callback_method_ = false;
  };

  RpcProcessor* rpc_processor_ = nullptr;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_IN_PROCESS_HANDLE_H_
