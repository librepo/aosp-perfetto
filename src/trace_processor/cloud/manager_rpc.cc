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

#include "src/trace_processor/cloud/manager_rpc.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/manager_session.h"
#include "perfetto/protozero/field.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/trace_processor/cloud/trace_processor_rpc_handler.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"
#include "protos/perfetto/trace_processor/trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {
namespace {

using protos::pbzero::CloudTraceProcessorRpcStream;
using RpcProto = protos::pbzero::CloudTraceProcessorRpc;
using TraceProcessorRpcProto = protos::pbzero::ManagerTraceProcessorRpcArgs;

std::vector<uint8_t> FatalError(base::Status error) {
  PERFETTO_CHECK(!error.ok());

  protozero::HeapBuffered<CloudTraceProcessorRpcStream> err_msg;
  err_msg->add_msg()->set_fatal_error(error.c_message());
  return err_msg.SerializeAsArray();
}

std::vector<std::string> ToStringVector(
    protozero::RepeatedFieldIterator<protozero::ConstChars> it) {
  std::vector<std::string> res;
  for (; it; ++it) {
    res.emplace_back((*it).ToStdString());
  }
  return res;
}

}  // namespace

ManagerRpc::ManagerRpc(std::unique_ptr<Manager> manager)
    : manager_(std::move(manager)) {}
ManagerRpc::~ManagerRpc() = default;

void ManagerRpc::Append(const void* data, size_t len) {
  rxbuf_.Append(data, len);
}

base::Stream<std::vector<uint8_t>> ManagerRpc::HandleOneRequest() {
  auto msg = rxbuf_.ReadMessage();
  if (!msg.valid()) {
    if (msg.fatal_framing_error) {
      return base::StreamOf(FatalError(base::ErrStatus("RPC framing error")));
    }
    return base::EmptyStream<std::vector<uint8_t>>();
  }
  return ParseOneRequest(msg.start, msg.len);
}

// [data, len] here is a tokenized TraceProcessorRpc proto message, without
// the size header.
base::Stream<std::vector<uint8_t>> ManagerRpc::ParseOneRequest(
    const uint8_t* data,
    size_t len) {
  RpcProto::Decoder req(data, len);

  // We allow restarting the sequence from 0. This happens when refreshing the
  // browser while using the external trace_processor_shell --httpd.
  if (req.seq() != 0 && rx_seq_id_ != 0 && req.seq() != rx_seq_id_ + 1) {
    return base::StreamOf(
        FatalError(base::ErrStatus("RPC request out of order. Expected %" PRId64
                                   ", got %" PRId64 " (ERR:rpc_seq)",
                                   rx_seq_id_ + 1, req.seq())));
  }
  rx_seq_id_ = req.seq();

  // The static cast is to prevent that the compiler breaks future proofness.
  const int req_type = static_cast<int>(req.request());
  // static const char kErrFieldNotSet[] = "RPC error: request field not set";
  switch (req_type) {
    case RpcProto::CTPM_MANAGER_SESSION_CREATE: {
      protos::pbzero::ManagerSessionCreateArgs::Decoder args(
          req.manager_session_create_args());
      std::vector<std::string> traces = ToStringVector(args.traces());
      return manager_->NewSession()
          .ContinueWith([this, traces](std::unique_ptr<ManagerSession> res) {
            std::string session_id = res->session_id();
            sessions_.Insert(session_id, std::move(res));
            return res->Init(traces).ContinueWith(
                [session_id](base::Status status) {
                  return std::make_pair(session_id, status);
                });
          })
          .ContinueWithStream([this](std::pair<std::string, base::Status> res) {
            if (!res.second.ok()) {
              return base::StreamOf(FatalError(res.second));
            }
            protozero::HeapBuffered<RpcProto> resp;
            resp->set_seq(tx_seq_id_++);
            resp->set_response(RpcProto::CTPM_MANAGER_SESSION_CREATE);

            auto* session_resp = resp->set_manager_session_create_response();
            session_resp->set_session_id(res.first);
            return base::StreamOf(resp.SerializeAsArray());
          });
    }
    case RpcProto::CTPM_MANAGER_TRACE_PROCESSOR_RPC: {
      TraceProcessorRpcProto::Decoder tp_rpc(req.manager_rpc_args());
      auto tp_req = tp_rpc.request();

      std::string session_id = tp_rpc.session_id().ToStdString();
      auto* session_ptr = sessions_.Find(session_id);
      if (!session_ptr) {
        return base::StreamOf(FatalError(
            base::ErrStatus("Unknown session id %s", session_id.c_str())));
      }
      ManagerSession* session = session_ptr->get();
      uint32_t size = static_cast<uint32_t>(tp_req.size);

      static constexpr uint32_t kResponseField = protos::pbzero::
          ManagerTraceProcessorRpcResponse::kResponseFieldNumber;
      return session->TraceProcessorRpc(tp_req.data, size)
          .Map([this, seen_error = false](RpcResponse rpc_resp) mutable {
            if (!rpc_resp.error.ok()) {
              PERFETTO_CHECK(!seen_error);
              seen_error = true;
              return FatalError(rpc_resp.error);
            }
            protozero::HeapBuffered<RpcProto> resp;
            resp->set_seq(tx_seq_id_++);
            resp->set_response(RpcProto::CTPM_MANAGER_SESSION_CREATE);

            auto* manager_rpc_resp = resp->set_manager_rpc_response();
            manager_rpc_resp->set_trace(rpc_resp.trace);
            manager_rpc_resp->AppendBytes(kResponseField,
                                          rpc_resp.rpc_bytes.data(),
                                          rpc_resp.rpc_bytes.size());
            return resp.SerializeAsArray();
          });
    }
    default: {
      // This can legitimately happen if the client is newer. We reply with a
      // generic "unkown request" response, so the client can do feature
      // detection
      PERFETTO_DLOG("[RPC] Unknown request type (%d), size=%zu", req_type, len);
      // Response resp(tx_seq_id_++, req_type);
      // resp->set_invalid_request(
      //     static_cast<RpcProto::CloudTraceProcessorMethod>(req_type));
      break;
    }
  }  // switch(req_type)
  return base::EmptyStream<std::vector<uint8_t>>();
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
