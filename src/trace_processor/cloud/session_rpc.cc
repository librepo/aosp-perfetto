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

#include "perfetto/ext/trace_processor/cloud/session_rpc.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/task_runner_poller.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/protozero/proto_ring_buffer.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"
#include "protos/perfetto/trace_processor/trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

static const char kErrFieldNotSet[] = "RPC error: request field not set";

static constexpr uint32_t kTraceProcessorRpcResponseField =
    protos::pbzero::TraceProcessorRpcResponse::kResponseFieldNumber;

using SessionRpcStreamProto =
    protos::pbzero::CloudTraceProcessorSessionRpcStream;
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

SessionRpc::SessionRpc(base::TaskRunner* task_runner,
                       std::unique_ptr<Session> session)
    : task_runner_(task_runner), session_(std::move(session)) {}
SessionRpc::~SessionRpc() = default;

void SessionRpc::OnRpcRequest(const void* data, size_t len) {
  if (fatal_error_) {
    SendFatalError(base::ErrStatus("Session already failed"));
    return;
  }
  rxbuf_->Append(data, len);

  protozero::ProtoRingBuffer::Message msg;
  for (msg = rxbuf_->ReadMessage(); msg.valid(); msg = rxbuf_->ReadMessage()) {
    HandleRequest(msg.start, msg.len);
  }

  if (msg.fatal_framing_error) {
    SendFatalError(base::ErrStatus("RPC framing error"));
  }
}

void SessionRpc::HandleRequest(const uint8_t* data, size_t len) {
  SessionRpcProto::Decoder req(data, len);

  if (req.seq() != 0 && rx_seq_id_ != 0 && req.seq() != rx_seq_id_ + 1) {
    return SendFatalError(
        base::ErrStatus("RPC request out of order. Expected %" PRId64
                        ", got %" PRId64 " (ERR:rpc_seq)",
                        rx_seq_id_ + 1, req.seq()));
  }
  rx_seq_id_ = req.seq();

  // The static cast is to prevent that the compiler breaks future proofness.
  const int req_type = static_cast<int>(req.request());
  switch (req_type) {
    case SessionRpcProto::SM_SET_TRACES: {
      HandleSetTraces(req.set_traces_args());
      return;
    }
    case SessionRpcProto::SM_TRACE_PROCESSOR_RPC: {
      HandleRpc(req.rpc_args());
      return;
    }
    default: {
      // This can legitimately happen if the client is newer. We reply with a
      // generic "unkown request" response, so the client can do feature
      // detection
      PERFETTO_DLOG("[RPC] Unknown request type (%d), size=%zu", req_type, len);
      protozero::HeapBuffered<SessionRpcProto> resp;
      resp->set_seq(tx_seq_id_++);
      resp->set_invalid_request(
          static_cast<SessionRpcProto::SessionMethod>(req_type));
      SendResponse(resp.SerializeAsArray());
      return;
    }
  }  // switch(req_type)
  PERFETTO_FATAL("For GCC");
}

void SessionRpc::HandleSetTraces(protozero::ConstBytes init) {
  protos::pbzero::SetTracesArgs::Decoder args(init);
  std::vector<std::string> traces = ToStringVector(args.traces());
  if (traces.empty()) {
    return SendFatalError(base::ErrStatus(kErrFieldNotSet));
  }

  if (active_request_) {
    return SendFatalError(
        base::ErrStatus("Sessions cannot process parallel requests"));
  }

  base::Future<base::Status> init_future =
      session_->SetTraces(std::move(traces));
  active_request_ = base::TaskRunnerPoller::CreateAndStart(
      task_runner_, std::move(init_future), [this](base::Status res) {
        if (!res.ok()) {
          SendFatalError(res);
          active_request_.reset();
          return;
        }
        protozero::HeapBuffered<SessionRpcStreamProto> stream;
        auto* resp = stream->add_msg();
        resp->set_seq(tx_seq_id_++);
        resp->set_response(SessionRpcProto::SM_SET_TRACES);
        resp->set_set_traces_response();
        SendResponse(stream.SerializeAsArray());
        active_request_.reset();
      });
}

void SessionRpc::HandleRpc(protozero::ConstBytes rpc) {
  TraceProcessorRpcProto::Decoder tp_rpc(rpc);
  if (!tp_rpc.has_request()) {
    return SendFatalError(base::ErrStatus(kErrFieldNotSet));
  }

  if (active_request_) {
    return SendFatalError(
        base::ErrStatus("Sessions cannot process parallel requests"));
  }

  auto tp_req = tp_rpc.request();
  uint32_t size = static_cast<uint32_t>(tp_req.size);

  base::Stream<base::StatusOr<RpcResponse>> rpc_stream =
      session_->TraceProcessorRpc(tp_req.data, size);
  active_request_ = base::TaskRunnerPoller::CreateAndStart(
      task_runner_, std::move(rpc_stream),
      [this](base::StatusOr<RpcResponse> res) {
        if (!res.ok()) {
          SendFatalError(res.status());
          return;
        }
        protozero::HeapBuffered<SessionRpcStreamProto> stream;
        auto* resp = stream->add_msg();
        resp->set_seq(tx_seq_id_++);
        resp->set_response(SessionRpcProto::SM_TRACE_PROCESSOR_RPC);

        auto* manager_rpc_resp = resp->set_rpc_response();
        manager_rpc_resp->set_trace(res->trace);
        manager_rpc_resp->AppendBytes(kTraceProcessorRpcResponseField,
                                      res->rpc_bytes.data(),
                                      res->rpc_bytes.size());
        SendResponse(stream.SerializeAsArray());
      },
      [this] { active_request_.reset(); });
}

void SessionRpc::SendResponse(std::vector<uint8_t> data) {
  rpc_response_fn_(data.data(), static_cast<uint32_t>(data.size()));
}

void SessionRpc::SendFatalError(base::Status error) {
  PERFETTO_CHECK(!error.ok());

  protozero::HeapBuffered<SessionRpcStreamProto> err_msg;
  err_msg->add_msg()->set_fatal_error(error.c_message());
  auto vec = err_msg.SerializeAsArray();

  fatal_error_ = true;
  rpc_response_fn_(vec.data(), static_cast<uint32_t>(vec.size()));
  rpc_response_fn_(nullptr, 0);
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
