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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_SESSION_RPC_CLIENT_H_
#define SRC_TRACE_PROCESSOR_CLOUD_SESSION_RPC_CLIENT_H_

#include "perfetto/base/status.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_rpc.h"
#include "perfetto/protozero/field.h"

#include "protos/perfetto/trace_processor/cloud_trace_processor.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class SessionRpcClient : public Session {
 public:
  SessionRpcClient(SessionRpc::RequestWriter request_writer,
                   base::Stream<std::string> responses);

  base::Future<base::Status> SetTraces(
      const std::vector<std::string>&) override;
  base::Stream<base::StatusOr<RpcResponse>> TraceProcessorRpc(
      const uint8_t* data,
      uint32_t size) override;

 private:
  using SessionRpcProto = protos::pbzero::CloudTraceProcessorSessionRpc;

  class ResponseImpl
      : public base::FuturePollable<base::StatusOr<SessionRpcProto::Decoder>>,
        public base::StreamPollable<base::StatusOr<SessionRpcProto::Decoder>> {
   public:
    explicit ResponseImpl(SessionRpcProto::SessionMethod method,
                          SessionRpcClient* client);
    ~ResponseImpl() override;

    base::FuturePollResult<base::StatusOr<SessionRpcProto::Decoder>> Poll(
        base::PollContext& ctx) override;

    base::StreamPollResult<base::StatusOr<SessionRpcProto::Decoder>> PollNext(
        base::PollContext& ctx) override;

   private:
    SessionRpcProto::SessionMethod method_;
    SessionRpcClient* client_ = nullptr;
    std::string data_;
  };

  SessionRpcClient(SessionRpcClient&&) = delete;
  SessionRpcClient& operator=(SessionRpcClient&&) = delete;

  SessionRpc::RequestWriter request_writer_;
  base::Optional<base::Stream<std::string>> responses_;

  bool is_handling_request_ = false;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_SESSION_RPC_CLIENT_H_
