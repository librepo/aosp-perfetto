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

#include "src/trace_processor/cloud/in_process_handle.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "protos/perfetto/trace_processor/trace_processor.gen.h"
#include "src/trace_processor/cloud/trace_processor_handle.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

InProcessHandle::InProcessHandle(base::TaskRunner* task_runner,
                                 Environment* env,
                                 std::string trace_path,
                                 Callback* callback) {
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());

  std::condition_variable cv;
  std::mutex mutex;
  env->SpawnDetachedThread([this, trace_path, callback, &mutex, &cv] {
    Config config;
    config.ingest_ftrace_in_raw_table = false;

    RpcProcessor processor(std::move(trace_path),
                           TraceProcessor::CreateInstance(config), callback);
    {
      std::unique_lock<std::mutex> guard(mutex);
      rpc_processor_ = &processor;
      cv.notify_one();
    }
    processor.Run();
  });
  std::unique_lock<std::mutex> guard(mutex);
  cv.wait(guard, [this] { return rpc_processor_; });
}

InProcessHandle::~InProcessHandle() {
  rpc_processor_->Quit();
}

void InProcessHandle::ProcessRequest(
    const protos::gen::TraceProcessorRpc& req) {
  rpc_processor_->ProcessRequest(req);
}

void InProcessHandle::CancelRunningRpc() {
  rpc_processor_->CancelRunningRpc();
}

InProcessHandle::RpcProcessor::RpcProcessor(std::string trace_path,
                                            std::unique_ptr<TraceProcessor> tp,
                                            Callback* callback)
    : trace_path_(std::move(trace_path)),
      rpc_(std::move(tp)),
      callback_(callback) {
  rpc_.SetRpcResponseFunction(
      [this](const void* ptr, uint32_t len) { OnRpcResponse(ptr, len); });
}

void InProcessHandle::RpcProcessor::Run() {
  task_runner_.Run();
}

void InProcessHandle::RpcProcessor::Quit() {
  CancelRunningRpc();
  task_runner_.Quit();
}

void InProcessHandle::RpcProcessor::ProcessRequest(
    const protos::gen::TraceProcessorRpc& req) {
  cancel_running_rpc_.store(false);
  task_runner_.PostTask([this, req] {
    // Reset the terminal callback flag as we're now executing a new RPC.
    early_terminal_callback_method_ = false;

    protos::gen::TraceProcessorRpcStream stream;
    *stream.add_msg() = std::move(req);
    std::string serialized = stream.SerializeAsString();
    rpc_.OnRpcRequest(serialized.data(), serialized.size());
  });
}

void InProcessHandle::RpcProcessor::CancelRunningRpc() {
  cancel_running_rpc_.store(true);
  rpc_.Interrupt();
}

void InProcessHandle::RpcProcessor::OnRpcResponse(const void* data,
                                                  size_t size) {
  // After we send a terminal message before the caller has finished, we might
  // receive more messages (because we have no way of stopping execution of this
  // function) but we cannot forward anything as we are not allowed to send any
  // messages after a terminal method is executed.
  if (early_terminal_callback_method_) {
    return;
  }
  if (!data) {
    callback_->OnHandleError(
        trace_path_,
        base::ErrStatus("Trace %s closed RPC stream", trace_path_.c_str()));
    return;
  }
  if (cancel_running_rpc_.load()) {
    callback_->OnHandleCancelRunningRpc(trace_path_);
    early_terminal_callback_method_ = true;
    return;
  }
  response_buf_.Append(data, size);

  protozero::ProtoRingBuffer::Message message = response_buf_.ReadMessage();
  if (message.fatal_framing_error) {
    callback_->OnHandleError(trace_path_,
                             base::ErrStatus("Trace %s had fatal framing error",
                                             trace_path_.c_str()));
    return;
  }
  if (!message.valid()) {
    return;
  }

  protos::gen::TraceProcessorRpc resp;
  if (!resp.ParseFromArray(message.start, message.len)) {
    callback_->OnHandleError(
        trace_path_,
        base::ErrStatus("Trace %s failed to parse proto", trace_path_.c_str()));
    early_terminal_callback_method_ = true;
    return;
  }

  bool has_more = resp.has_query_result() &&
                  resp.query_result().batch_size() > 0 &&
                  !resp.query_result().batch().back().is_last_batch();
  if (!has_more && response_buf_.avail() != response_buf_.capacity()) {
    callback_->OnHandleError(
        trace_path_,
        base::ErrStatus(
            "Trace %s ring buffer had more data after reading everything",
            trace_path_.c_str()));
    return;
  }
  callback_->OnHandleResponse(trace_path_, resp, has_more);
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
