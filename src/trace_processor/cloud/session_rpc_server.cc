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

#include "src/trace_processor/cloud/session_rpc_server.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/futures/stream_combinators.h"
#include "perfetto/ext/base/futures/task_runner_poller.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_rpc.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/trace_processor/util/status_macros.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"
#include "protos/perfetto/trace_processor/trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

static constexpr uint32_t kTraceProcessorRpcResponseField =
    protos::pbzero::TraceProcessorRpcResponse::kResponseFieldNumber;

using SessionRpcProto = protos::pbzero::CloudTraceProcessorSessionRpc;
using TraceProcessorRpcProto = protos::pbzero::TraceProcessorRpcArgs;

std::vector<std::string> ToStringVector(
    protozero::RepeatedFieldIterator<protozero::ConstChars> it) {
  std::vector<std::string> res;
  for (; it; ++it) {
    res.emplace_back((*it).ToStdString());
  }
  return res;
}

}  // namespace

base::Stream<std::string> SessionRpc::CreateServerStream(
    std::unique_ptr<Session> session,
    base::Stream<std::string> requests) {
  return base::MakeStream<SessionRpcServerStream>(std::move(session),
                                                  std::move(requests));
}

SessionRpcServerStream::SessionRpcServerStream(
    std::unique_ptr<Session> session,
    base::Stream<std::string> requests)
    : session_(std::move(session)), requests_(std::move(requests)) {}

base::StreamPollResult<std::string> SessionRpcServerStream::PollNext(
    base::PollContext& ctx) {
  if (responses_future_) {
    ASSIGN_OR_RETURN_IF_PENDING_FUTURE(res, responses_future_->Poll(ctx));
    responses_future_ = base::nullopt;
    return res;
  }
  if (responses_stream_) {
    ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, responses_stream_->PollNext(ctx));
    if (res.IsDone()) {
      responses_stream_ = base::nullopt;
      protozero::HeapBuffered<SessionRpcProto> resp;
      resp->set_stream_end_response(true);
      return resp.SerializeAsString();
    }
    return res;
  }

  // TODO(lalitm): implement cancellation by always polling for a request and
  // clearing the active requests if cancelled.
  ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, requests_.PollNext(ctx));
  if (res.IsDone()) {
    return base::DonePollResult();
  }

  const auto* data = reinterpret_cast<const uint8_t*>(res->c_str());
  size_t len = res->size();
  SessionRpcProto::Decoder req(data, len);

  // The static cast is to prevent that the compiler breaks future proofness.
  const int req_type = static_cast<int>(req.request());
  switch (req_type) {
    case SessionRpcProto::SM_SET_TRACES:
      responses_future_ = HandleSetTraces(req.set_traces_args());
      break;
    case SessionRpcProto::SM_TRACE_PROCESSOR_RPC:
      responses_stream_ = HandleRpc(req.rpc_args());
      break;
    default: {
      // This can legitimately happen if the client is newer. We reply with
      // a generic "unkown request" response, so the client can do feature
      // detection
      PERFETTO_DLOG("[RPC] Unknown request type (%d), size=%zu", req_type, len);
      protozero::HeapBuffered<SessionRpcProto> resp;
      resp->set_invalid_request_response(
          static_cast<SessionRpcProto::SessionMethod>(req_type));
      return resp.SerializeAsString();
    }
  }
  return PollNext(ctx);
}

base::Future<std::string> SessionRpcServerStream::HandleSetTraces(
    protozero::ConstBytes init) {
  protos::pbzero::SetTracesArgs::Decoder args(init);
  return session_->SetTraces(ToStringVector(args.traces()))
      .ContinueWith([this](base::Status res) {
        if (!res.ok()) {
          return OnRpcFatalError(res);
        }
        protozero::HeapBuffered<SessionRpcProto> resp;
        resp->set_response(SessionRpcProto::SM_SET_TRACES);
        resp->set_set_traces_response();
        return resp.SerializeAsString();
      });
}

base::Stream<std::string> SessionRpcServerStream::HandleRpc(
    protozero::ConstBytes rpc) {
  TraceProcessorRpcProto::Decoder tp_rpc(rpc);
  if (!tp_rpc.has_request()) {
    return base::StreamOf(OnRpcFatalError(base::ErrStatus(
        "SessionRpcServerStream::HandleRpc: request field not set")));
  }
  auto tp_req = tp_rpc.request();
  uint32_t size = static_cast<uint32_t>(tp_req.size);
  return session_->TraceProcessorRpc(tp_req.data, size)
      .Map([this](base::StatusOr<RpcResponse> res) {
        if (!res.ok()) {
          return OnRpcFatalError(res.status());
        }

        protozero::HeapBuffered<SessionRpcProto> resp;
        resp->set_stream_response(SessionRpcProto::SM_TRACE_PROCESSOR_RPC);

        auto* rpc_resp = resp->set_rpc_response();
        rpc_resp->set_trace(res->trace);
        rpc_resp->AppendBytes(kTraceProcessorRpcResponseField,
                              res->rpc_bytes.data(), res->rpc_bytes.size());
        return resp.SerializeAsString();
      });
}

std::string SessionRpcServerStream::OnRpcFatalError(base::Status error) {
  PERFETTO_CHECK(!error.ok());
  protozero::HeapBuffered<SessionRpcProto> resp;
  resp->set_fatal_error_response(error.c_message());
  return resp.SerializeAsString();
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
