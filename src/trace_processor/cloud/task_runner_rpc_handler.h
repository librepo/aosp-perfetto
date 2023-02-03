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
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/event_fd.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/base/waitable_event.h"
#include "src/protozero/proto_ring_buffer.h"
#include "src/trace_processor/cloud/trace_processor_rpc_handler.h"
#include "src/trace_processor/rpc/rpc.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class TaskRunnerRpcHandler : public TraceProcessorRpcHandler {
 public:
  TaskRunnerRpcHandler(std::string trace_path, base::ThreadPool*);

  base::Stream<base::StatusOr<RpcResponse>> TraceProcessorRpc(
      const uint8_t* data,
      uint32_t size) override;

 private:
  struct Request {
   public:
    explicit Request(std::shared_ptr<Rpc>, std::shared_ptr<std::atomic<bool>>);
    ~Request();

    void RunOnTaskRunnerThread(std::vector<uint8_t> data);
    base::StreamPollResult<base::StatusOr<std::string>> ReadResponse(
        base::PollContext& ctx);

    void Cancel();

   private:
    // Only accessed on task runner thread.
    std::shared_ptr<Rpc> rpc_;
    std::shared_ptr<std::atomic<bool>> is_request_active_;

    // Protected by mutex.
    std::mutex mutex_;
    protozero::ProtoRingBuffer resp_buf_;
    std::deque<base::StatusOr<std::string>> resps_;
    base::EventFd buf_added_;
    bool is_all_data_added_to_buffer_ = false;
  };
  class ResponsePollable
      : public base::StreamPollable<base::StatusOr<RpcResponse>> {
   public:
    explicit ResponsePollable(std::shared_ptr<Request>, std::string);
    ~ResponsePollable() override;

    base::StreamPollResult<base::StatusOr<RpcResponse>> PollNext(
        base::PollContext&) override;

   private:
    std::shared_ptr<Request> request_;
    std::string trace_path_;
  };

  base::ThreadPool* thread_pool_ = nullptr;
  std::shared_ptr<Rpc> rpc_;
  std::shared_ptr<std::atomic<bool>> is_request_active_;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_TASK_RUNNER_RPC_HANDLER_H_
