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

#include <signal.h>

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/pipe.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/trace_processor.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

class RpcResponseSource
    : public base::StreamPollable<base::StatusOr<RpcResponse>> {
 public:
  explicit RpcResponseSource(
      base::ScopedPlatformHandle read_handle,
      std::string trace,
      std::function<void()> on_close = [] {});
  ~RpcResponseSource() override;

  virtual base::StreamPollResult<base::StatusOr<RpcResponse>> Poll(
      base::PollContext&) override;

 private:
  base::Optional<base::StatusOr<RpcResponse>> ReadResponseFromBuffer();

  base::ScopedPlatformHandle read_handle_;
  std::string trace_;
  std::function<void()> on_close_;

  std::unique_ptr<std::array<uint8_t, 4096>> buffer_;
  protozero::ProtoRingBuffer proto_buffer_;
};

RpcResponseSource::RpcResponseSource(base::ScopedPlatformHandle read_handle,
                                     std::string trace,
                                     std::function<void()> on_close)
    : read_handle_(std::move(read_handle)),
      trace_(std::move(trace)),
      on_close_(std::move(on_close)),
      buffer_(new std::array<uint8_t, 4096>()) {}

RpcResponseSource::~RpcResponseSource() {
  // It's very important we do this *before* we call |on_close_| as we can
  // deadlock if the caller waits for the read end of the pipe to close to
  // signal lack of interest in the response.
  read_handle_.reset();
  on_close_();
}

base::StreamPollResult<base::StatusOr<RpcResponse>> RpcResponseSource::Poll(
    base::PollContext& context) {
  base::Optional<base::StatusOr<RpcResponse>> opt_resp =
      ReadResponseFromBuffer();
  if (opt_resp) {
    return std::move(*opt_resp);
  }

  for (;;) {
    // DNS: this is not going to compile on Windows.
    ssize_t res =
        base::Read(read_handle_.get(), buffer_->data(), buffer_->size());
    if (res == 0) {
      return base::DonePollResult();
    }
    if (res < 0) {
      if (base::IsAgain(errno)) {
        context.RegisterInterested(read_handle_.get());
        return base::PendingPollResult();
      }
      return base::StatusOr<RpcResponse>(base::ErrStatus(
          "Error reading from trace pipe (%d: %s)", errno, strerror(errno)));
    }
    proto_buffer_.Append(buffer_->data(), static_cast<uint32_t>(res));

    opt_resp = ReadResponseFromBuffer();
    if (opt_resp) {
      return std::move(*opt_resp);
    }
  }
}

base::Optional<base::StatusOr<RpcResponse>>
RpcResponseSource::ReadResponseFromBuffer() {
  protozero::ProtoRingBuffer::Message msg = proto_buffer_.ReadMessage();
  if (!msg.valid()) {
    return base::nullopt;
  }
  if (msg.fatal_framing_error) {
    return base::ErrStatus("Fatal framing error in trace");
  }
  return RpcResponse{std::vector<uint8_t>(msg.start, msg.end()), trace_};
}

}  // namespace

TaskRunnerRpcHandler::TaskRunnerRpcHandler(std::string trace_path,
                                           base::TaskRunner* task_runner)
    : TraceProcessorRpcHandler(std::move(trace_path)),
      task_runner_(task_runner) {
  // DNS: this is not going to compile on windows
  // We expect this thread to receive SIGPIPE on request cancellation: don't
  // kill the process in that case.
  signal(SIGPIPE, SIG_IGN);

  Config config;
  config.ingest_ftrace_in_raw_table = false;
  rpc_.reset(new Rpc(TraceProcessor::CreateInstance(config)));
}

TaskRunnerRpcHandler::~TaskRunnerRpcHandler() {
  CancelAndWaitForRequestCompletion();
}

base::Stream<base::StatusOr<RpcResponse>>
TaskRunnerRpcHandler::TraceProcessorRpc(const uint8_t* data, uint32_t size) {
  PERFETTO_CHECK(request_.expired());

  // TODO(lalitm): this can be significantly optimized as we're making at least
  // one more copy than necessary.
  static constexpr uint32_t kStreamTag =
      protozero::proto_utils::MakeTagLengthDelimited(1);

  std::vector<uint8_t> owned_data;
  owned_data.resize(protozero::proto_utils::kMaxSimpleFieldEncodedSize + size);

  uint8_t* start = owned_data.data();
  uint8_t* end = start;

  end = protozero::proto_utils::WriteVarInt(kStreamTag, end);
  end = protozero::proto_utils::WriteVarInt(size, end);
  end = std::copy(data, data + size, end);

  owned_data.resize(static_cast<uint32_t>(end - start));

  auto pipes = base::Pipe::Create(base::Pipe::kRdNonBlock);

  auto req = std::make_shared<Request>(rpc_.get(), std::move(pipes.wr),
                                       std::move(owned_data));
  task_runner_->PostTask([req]() mutable { req->ExecuteOnTaskRunnerThread(); });
  request_ = std::move(req);
  return base::MakeStream<RpcResponseSource>(
      std::move(pipes.rd), trace_path(),
      [this] { CancelAndWaitForRequestCompletion(); });
}

void TaskRunnerRpcHandler::CancelAndWaitForRequestCompletion() {
  std::shared_ptr<Request> request = request_.lock();
  if (request) {
    request->CancelAndWaitForCompletion();
  }
}

TaskRunnerRpcHandler::Request::Request(
    Rpc* rpc,
    base::ScopedPlatformHandle response_write_handle,
    std::vector<uint8_t> serialized_request)
    : rpc_(rpc),
      response_write_handle_(std::move(response_write_handle)),
      serialized_request_(std::move(serialized_request)) {}

void TaskRunnerRpcHandler::Request::ExecuteOnTaskRunnerThread() {
  rpc_->SetRpcResponseFunction(
      [this](const void* ptr, uint32_t len) { OnRpcResponse(ptr, len); });
  rpc_->OnRpcRequest(serialized_request_.data(), serialized_request_.size());
  rpc_->SetRpcResponseFunction(nullptr);
  done_.Notify();
}

void TaskRunnerRpcHandler::Request::OnRpcResponse(const void* data,
                                                  uint32_t size) {
  if (ignore_future_responses_) {
    return;
  }
  if (!data) {
    ignore_future_responses_ = true;
    return;
  }
  const uint8_t* start = static_cast<const uint8_t*>(data);
  const uint8_t* end = static_cast<const uint8_t*>(data) + size;
  for (const uint8_t* p = start; p < end; p += 4096) {
    uint32_t len = std::min(static_cast<uint32_t>(end - p), 4096u);
    ssize_t res = base::WriteAllHandle(*response_write_handle_, p, len);
    if (res < 0) {
      PERFETTO_PLOG(
          "Error while writing trace processor pipe: this is normal and "
          "harmless if this is EPIPE");
      ignore_future_responses_ = true;
      return;
    }
    PERFETTO_CHECK(res == len);
  }
}

void TaskRunnerRpcHandler::Request::CancelAndWaitForCompletion() {
  rpc_->InterruptQuery();
  done_.Wait();
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
