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

#include "src/trace_processor/cloud/task_runner_rpc_handler.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/threading/thread_pool.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "src/protozero/proto_ring_buffer.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

TaskRunnerRpcHandler::TaskRunnerRpcHandler(std::string trace_path,
                                           base::ThreadPool* thread_pool)
    : TraceProcessorRpcHandler(std::move(trace_path)),
      thread_pool_(thread_pool),
      is_request_active_(new std::atomic<bool>(false)) {
  Config config;
  config.ingest_ftrace_in_raw_table = false;
  rpc_.reset(new Rpc(TraceProcessor::CreateInstance(config)));
}

base::Stream<base::StatusOr<RpcResponse>>
TaskRunnerRpcHandler::TraceProcessorRpc(const uint8_t* data, uint32_t size) {
  if (is_request_active_->load()) {
    return base::StreamOf<base::StatusOr<RpcResponse>>(
        base::ErrStatus("Request is already in flight"));
  }

  // TODO(lalitm): this can be significantly optimized as we're making at least
  // one more copy than necessary.
  static constexpr uint32_t kStreamTag =
      protozero::proto_utils::MakeTagLengthDelimited(1);

  std::vector<uint8_t> serialized_req;
  serialized_req.resize(protozero::proto_utils::kMaxSimpleFieldEncodedSize +
                        size);

  uint8_t* start = serialized_req.data();
  uint8_t* end = start;

  end = protozero::proto_utils::WriteVarInt(kStreamTag, end);
  end = protozero::proto_utils::WriteVarInt(size, end);
  end = std::copy(data, data + size, end);

  serialized_req.resize(static_cast<uint32_t>(end - start));

  std::shared_ptr<Request> request(new Request(rpc_, is_request_active_));
  thread_pool_->PostTask([request, serialized_req]() {
    request->RunOnTaskRunnerThread(std::move(serialized_req));
  });
  return base::MakeStream<ResponsePollable>(nullptr, trace_path());
}

TaskRunnerRpcHandler::Request::Request(
    std::shared_ptr<Rpc> rpc,
    std::shared_ptr<std::atomic<bool>> is_request_active)
    : rpc_(std::move(rpc)), is_request_active_(std::move(is_request_active)) {
  PERFETTO_DCHECK(!is_request_active_);
  is_request_active_->store(true);
}

TaskRunnerRpcHandler::Request::~Request() {
  PERFETTO_DCHECK(is_request_active_);
  is_request_active_->store(false);
}

void TaskRunnerRpcHandler::Request::RunOnTaskRunnerThread(
    std::vector<uint8_t> serialized_req) {
  rpc_->SetRpcResponseFunction([this](const void* data, uint32_t size) {
    // TODO(lalitm): this will buffer the entire result of the query: this is
    // bad becuase this can be a lot of data. Change the RPC API to propogate
    // backpressure through that API as well.
    std::lock_guard<std::mutex> guard(mutex_);
    resp_buf_.Append(data, size);

    protozero::ProtoRingBuffer::Message msg = resp_buf_.ReadMessage();
    if (msg.valid()) {
      resps_.emplace_back(
          base::StatusOr<std::string>(std::string(msg.start, msg.end())));
      buf_added_.Notify();
      return;
    }
    if (msg.fatal_framing_error) {
      resps_.emplace_back(base::StatusOr<std::string>(
          base::ErrStatus("Framing failure when reading responses")));
      buf_added_.Notify();
      return;
    }
  });
  rpc_->OnRpcRequest(serialized_req.data(), serialized_req.size());
  rpc_->SetRpcResponseFunction(nullptr);
  {
    std::lock_guard<std::mutex> guard(mutex_);
    is_all_data_added_to_buffer_ = true;
    buf_added_.Notify();
  }
}

void TaskRunnerRpcHandler::Request::Cancel() {
  rpc_->InterruptQuery();
}

base::StreamPollResult<base::StatusOr<std::string>>
TaskRunnerRpcHandler::Request::ReadResponse(base::PollContext& ctx) {
  std::lock_guard<std::mutex> guard(mutex_);
  if (!resps_.empty()) {
    base::StatusOr<std::string> res = std::move(resps_.front());
    resps_.pop_front();
    return res;
  }
  if (is_all_data_added_to_buffer_) {
    PERFETTO_CHECK(resp_buf_.capacity() == resp_buf_.avail());
    return base::DonePollResult();
  }
  ctx.RegisterInterested(buf_added_.fd());
  return base::PendingPollResult();
}

TaskRunnerRpcHandler::ResponsePollable::ResponsePollable(
    std::shared_ptr<Request> request,
    std::string trace_path)
    : request_(std::move(request)), trace_path_(std::move(trace_path)) {}

TaskRunnerRpcHandler::ResponsePollable::~ResponsePollable() {
  request_->Cancel();
}

base::StreamPollResult<base::StatusOr<RpcResponse>>
TaskRunnerRpcHandler::ResponsePollable::PollNext(base::PollContext& ctx) {
  ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, request_->ReadResponse(ctx));
  if (res.IsDone()) {
    return base::DonePollResult();
  }
  if (!res->ok()) {
    return base::StatusOr<RpcResponse>(res->status());
  }
  return base::StatusOr<RpcResponse>(
      RpcResponse{std::move(res->value()), trace_path_});
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
