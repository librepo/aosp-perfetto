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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_SESSION_SHARD_IMPL_H_
#define SRC_TRACE_PROCESSOR_CLOUD_SESSION_SHARD_IMPL_H_

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "src/trace_processor/cloud/task_runner_proxy.h"
#include "src/trace_processor/cloud/trace_processor_handle.h"

#include "protos/perfetto/trace_processor/cloud/session_shard.gen.h"
#include "protos/perfetto/trace_processor/trace_processor.gen.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

class SessionShardImpl : public SessionShard,
                         public TaskRunnerExecutor<SessionShardImpl>,
                         public TraceProcessorHandle::Callback,
                         public Environment::FileReader::Callback {
 public:
  explicit SessionShardImpl(base::TaskRunner*,
                            Environment*,
                            std::string worker_id,
                            base::ThreadSafeWeakPtr<SessionShard::Callback>);

  void ProcessRequest(const Request&) override;

 private:
  using InitRequest = protos::gen::CloudTraceProcessorShardRequest::Init;
  using SetTracesRequest =
      protos::gen::CloudTraceProcessorShardRequest::SetTraces;
  using RpcRequest = protos::gen::CloudTraceProcessorRpcRequest;
  using TraceProcessorRpc = protos::gen::TraceProcessorRpc;

  enum class State {
    kIdle,
    kSyncProcessingRequest,
    kWaitingForHandleLoad,
    kWaitingForHandleRpc,
    kWaitingForHandleCancelRunningRpc,
  };
  struct HandleWrapper {
    std::unique_ptr<TraceProcessorHandle> handle;
    std::unique_ptr<Environment::FileReader> file_reader;
  };

  void ProcessCancelRunningRpc();
  void ProcessInit(const InitRequest&);
  void ProcessSetTraces(const SetTracesRequest&);
  void ProcessRpc(const RpcRequest&);

  void ReadNextForHandle(HandleWrapper*);

  // TraceProcessorHandle::Callback implementation.
  void OnHandleResponse(const std::string& path,
                        const TraceProcessorRpc& response,
                        bool has_more) override;
  void OnHandleError(const std::string& path, base::Status status) override;
  void OnHandleCancelRunningRpc(const std::string& path) override;

  void OnHandleLoadingResponse(const std::string& path,
                               const TraceProcessorRpc& response);
  void OnHandleRpcResponse(const std::string& path,
                           const TraceProcessorRpc& response,
                           bool has_more);
  void OnHandleCancelRunningRpcResponse(const std::string& path, bool has_more);

  // FileReader::Callback implementation.
  void OnFileRead(const std::string& path, std::string data) override;
  void OnFileReaderError(base::Status) override;

  void SendResponse(Response);
  void SendError(base::Status status);

  base::TaskRunner* task_runner_ = nullptr;
  Environment* environment_ = nullptr;
  base::ThreadSafeWeakPtr<SessionShard::Callback> callback_;

  std::string session_id_;

  State state_ = State::kIdle;
  std::unordered_set<std::string> active_handles_;
  base::FlatHashMap<std::string, HandleWrapper> handles_;

  base::Status error_ = base::OkStatus();

  PERFETTO_THREAD_CHECKER(thread_checker_)

  // Keep these last.
  base::WeakPtrFactory<SessionShardImpl> weak_ptr_factory_{this};
};

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_SESSION_SHARD_IMPL_H_
