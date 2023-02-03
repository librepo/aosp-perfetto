/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/cloud/session_rpc_client.h"

#include <memory>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_rpc.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/trace_processor/util/status_macros.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

namespace {
using SessionRpcProto = protos::pbzero::CloudTraceProcessorSessionRpc;

static constexpr uint32_t kTraceProcessorRpcRequestField =
    protos::pbzero::TraceProcessorRpcArgs::kRequestFieldNumber;

}  // namespace

std::unique_ptr<Session> SessionRpc::CreateClientSession(
    RequestWriter request_writer,
    base::Stream<std::string> responses) {
  return std::unique_ptr<Session>(
      new SessionRpcClient(std::move(request_writer), std::move(responses)));
}

SessionRpcClient::SessionRpcClient(SessionRpc::RequestWriter request_writer,
                                   base::Stream<std::string> responses)
    : request_writer_(std::move(request_writer)),
      responses_(std::move(responses)) {}

base::Future<base::Status> SessionRpcClient::SetTraces(
    const std::vector<std::string>& traces) {
  if (!responses_) {
    return base::ErrStatus("Already failed fatally in previous invocation");
  }
  if (is_handling_request_) {
    return base::ErrStatus("Cannot process parallel requests");
  }

  protozero::HeapBuffered<SessionRpcProto> req;
  req->set_request(SessionRpcProto::SM_SET_TRACES);

  auto* set_traces = req->set_set_traces_args();
  for (const auto& trace : traces) {
    set_traces->add_traces(trace);
  }

  RETURN_IF_ERROR(request_writer_(req.SerializeAsString()));
  return base::MakeFuture<ResponseImpl>(SessionRpcProto::SM_SET_TRACES, this)
      .ContinueWith([](base::StatusOr<SessionRpcProto::Decoder> decoder_or) {
        RETURN_IF_ERROR(decoder_or.status());
        if (!decoder_or->has_set_traces_response()) {
          return base::ErrStatus("Set traces response does not exist");
        }
        return base::OkStatus();
      });
}

base::Stream<base::StatusOr<RpcResponse>> SessionRpcClient::TraceProcessorRpc(
    const uint8_t* data,
    uint32_t size) {
  if (!responses_) {
    return base::StreamOf<base::StatusOr<RpcResponse>>(
        base::ErrStatus("Already failed fatally in previous invocation"));
  }
  if (is_handling_request_) {
    return base::StreamOf<base::StatusOr<RpcResponse>>(
        base::ErrStatus("Cannot process parallel requests"));
  }
  protozero::HeapBuffered<SessionRpcProto> req;
  req->set_request(SessionRpcProto::SM_TRACE_PROCESSOR_RPC);

  auto* rpc_args = req->set_rpc_args();
  rpc_args->AppendBytes(kTraceProcessorRpcRequestField, data, size);

  base::Status status = request_writer_(req.SerializeAsString());
  if (!status.ok()) {
    return base::StreamOf<base::StatusOr<RpcResponse>>(std::move(status));
  }
  return base::MakeStream<ResponseImpl>(SessionRpcProto::SM_TRACE_PROCESSOR_RPC,
                                        this)
      .Map([](base::StatusOr<SessionRpcProto::Decoder> decoder_or)
               -> base::StatusOr<RpcResponse> {
        RETURN_IF_ERROR(decoder_or.status());
        if (!decoder_or->has_rpc_response()) {
          return base::ErrStatus("Set traces response does not exist");
        }
        protos::pbzero::TraceProcessorRpcResponse::Decoder r(
            decoder_or->rpc_response());
        if (!r.has_response() || !r.has_trace()) {
          return base::ErrStatus("Set traces is missing response or trace");
        }
        return RpcResponse{r.response().ToStdString(), r.trace().ToStdString()};
      });
}

SessionRpcClient::ResponseImpl::ResponseImpl(
    SessionRpcProto::SessionMethod method,
    SessionRpcClient* client)
    : method_(method), client_(client) {
  PERFETTO_CHECK(!client_->is_handling_request_);
  client_->is_handling_request_ = true;
}

SessionRpcClient::ResponseImpl::~ResponseImpl() {
  PERFETTO_CHECK(client_->is_handling_request_);
  client_->is_handling_request_ = false;
}

base::FuturePollResult<base::StatusOr<SessionRpcProto::Decoder>>
SessionRpcClient::ResponseImpl::Poll(base::PollContext& ctx) {
  ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, client_->responses_->PollNext(ctx));
  if (res.IsDone()) {
    return base::StatusOr<SessionRpcProto::Decoder>(base::ErrStatus(
        "Response stream terminated before reaching finishing response"));
  }
  data_ = res.item();
  SessionRpcProto::Decoder decoder(data_);
  if (decoder.has_fatal_error_response()) {
    return base::StatusOr<SessionRpcProto::Decoder>(base::ErrStatus(
        "%s", decoder.fatal_error_response().ToStdString().c_str()));
  }
  if (decoder.response() != method_) {
    return base::StatusOr<SessionRpcProto::Decoder>(
        base::ErrStatus("Received response method %d did not match expected %d",
                        decoder.response(), method_));
  }
  return base::StatusOr<SessionRpcProto::Decoder>(std::move(decoder));
}

base::StreamPollResult<base::StatusOr<SessionRpcProto::Decoder>>
SessionRpcClient::ResponseImpl::PollNext(base::PollContext& ctx) {
  ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, client_->responses_->PollNext(ctx));
  if (res.IsDone()) {
    return base::StatusOr<SessionRpcProto::Decoder>(base::ErrStatus(
        "Response stream terminated before reaching finishing response"));
  }
  data_ = res.item();
  SessionRpcProto::Decoder decoder(data_);
  if (decoder.has_fatal_error_response()) {
    return base::StatusOr<SessionRpcProto::Decoder>(base::ErrStatus(
        "%s", decoder.fatal_error_response().ToStdString().c_str()));
  }
  if (decoder.stream_end_response()) {
    return base::DonePollResult();
  }
  if (decoder.stream_response() != method_) {
    return base::StatusOr<SessionRpcProto::Decoder>(
        base::ErrStatus("Received response method %d did not match expected %d",
                        decoder.response(), method_));
  }
  return base::StatusOr<SessionRpcProto::Decoder>(std::move(decoder));
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
