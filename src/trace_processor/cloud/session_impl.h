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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_SESSION_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_SESSION_IMPL_H_

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/trace_processor/cloud/assigner.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "protos/perfetto/trace_processor/cloud/session.gen.h"
#include "src/trace_processor/cloud/task_runner_proxy.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class SessionImpl : public Session,
                    public TaskRunnerExecutor<SessionImpl>,
                    public SessionShard::Callback {
 public:
  explicit SessionImpl(
      base::TaskRunner*,
      TraceAssigner*,
      const base::FlatHashMap<std::string, std::unique_ptr<Worker>>&,
      std::string session_id,
      base::ThreadSafeWeakPtr<Session::Callback>);
  ~SessionImpl() override;

  void ProcessRequest(const Request&) override;

 private:
  using InitRequest = protos::gen::CloudTraceProcessorSessionRequest::Init;
  using RpcRequest = protos::gen::CloudTraceProcessorRpcRequest;

  enum class State {
    kIdle,
    kSyncProcessingRequest,
    kWaitingForShardInit,
    kWaitingForShardLoad,
    kWaitingForShardRpc,
    kWaitingForShardCancelRunningRpc,
  };

  void ProcessCancel();
  void ProcessInit(const InitRequest&);
  void ProcessRpc(const RpcRequest&);

  // SessionShard::Callback implementation.
  void OnShardResponse(const std::string& worker_id,
                       const SessionShard::Response&) override;
  void OnShardError(const std::string& worker_id, base::Status) override;

  void OnShardInitResponse(const std::string& worker_id);
  void OnShardLoadingResponse(const std::string& worker_id);
  void OnShardRpcResponse(const std::string& worker_id,
                          const SessionShard::Response&);
  void OnShardCancelRunningRpcResponse(const std::string& worker_id,
                                       const SessionShard::Response&);

  void SendResponse(Response);
  void SendError(base::Status status);

  TraceAssigner* assigner_ = nullptr;
  base::ThreadSafeWeakPtr<Session::Callback> callback_;
  base::FlatHashMap<std::string, std::unique_ptr<SessionShard>> shards_;

  State state_ = State::kIdle;
  std::vector<std::string> traces_;
  std::unordered_set<std::string> active_shards_;

  base::Status error_ = base::OkStatus();

  PERFETTO_THREAD_CHECKER(thread_checker_)

  // Keep this last.
  base::WeakPtrFactory<SessionImpl> weak_ptr_factory_{this};
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_SESSION_IMPL_H_
