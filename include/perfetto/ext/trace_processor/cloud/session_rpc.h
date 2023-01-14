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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_RPC_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_RPC_H_

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <stddef.h>
#include <stdint.h>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/task_runner_poller.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/protozero/field.h"

namespace protozero {
class ProtoRingBuffer;
}

namespace perfetto {
namespace trace_processor {
namespace cloud {

class SessionRpc {
 public:
  explicit SessionRpc(base::TaskRunner* task_runner, std::unique_ptr<Session>);
  ~SessionRpc();

  using RpcResponseFunction = void(const void* /*data*/, uint32_t /*len*/);
  void SetRpcResponseFunction(std::function<RpcResponseFunction> f) {
    rpc_response_fn_ = f;
  }

  void OnRpcRequest(const void* data, size_t len);

 private:
  SessionRpc(SessionRpc&&) = delete;
  SessionRpc& operator=(SessionRpc&&) = delete;

  void HandleRequest(const uint8_t* data, size_t len);

  void HandleSetTraces(protozero::ConstBytes);
  void HandleRpc(protozero::ConstBytes);

  void SendResponse(std::vector<uint8_t> data);
  void SendFatalError(base::Status error);

  base::TaskRunner* task_runner_;
  std::unique_ptr<Session> session_;

  std::function<RpcResponseFunction> rpc_response_fn_;

  std::unique_ptr<protozero::ProtoRingBuffer> rxbuf_;
  int64_t tx_seq_id_ = 0;
  int64_t rx_seq_id_ = 0;

  std::unique_ptr<base::TaskRunnerPoller> active_request_;
  bool fatal_error_ = false;
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_CLOUD_SESSION_RPC_H_
