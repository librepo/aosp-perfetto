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

#include "src/trace_processor/cloud/session_impl.h"
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "protos/perfetto/trace_processor/cloud/rpc.gen.h"
#include "protos/perfetto/trace_processor/cloud/session.gen.h"
#include "protos/perfetto/trace_processor/cloud/session_shard.gen.h"
#include "protos/perfetto/trace_processor/trace_processor.gen.h"
#include "src/trace_processor/cloud/task_runner_proxy.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

SessionImpl::SessionImpl(
    base::TaskRunner* task_runner,
    TraceAssigner* assigner,
    const base::FlatHashMap<std::string, std::unique_ptr<Worker>>& workers,
    std::string session_id,
    base::ThreadSafeWeakPtr<Session::Callback> callback)
    : Session(std::move(session_id)),
      TaskRunnerExecutor(task_runner),
      assigner_(assigner),
      callback_(std::move(callback)) {
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
  BindWeakCallback(weak_ptr_factory_.GetWeakPtr());

  for (auto it = workers.GetIterator(); it; ++it) {
    shards_.Insert(it.key(), it.value()->NewSessionShard(this));
  }
}

SessionImpl::~SessionImpl() {
  assigner_->DecrementTraceRefcount(traces_);
}

void SessionImpl::ProcessRequest(const Request& req) {
  ExecuteOnTaskRunnerIfAlive([this, req] {
    PERFETTO_DCHECK_THREAD(thread_checker_);

    // |kSyncProcessingRequest| is a temporary state which should only be active
    // within processing of a single request and so should never be seen outside
    // on the entry of a new request.
    PERFETTO_CHECK(state_ != State::kSyncProcessingRequest);

    if (!error_.ok()) {
      callback_.LockAndExecuteIfValid([this](Session::Callback* callback) {
        callback->OnSessionError(
            session_id().c_str(),
            base::ErrStatus("Session %s permanently failed. Previous error: %s",
                            session_id().c_str(), error_.c_message()));
      });
      return;
    }

    // Allow processing cancellation even while we are not idle.
    if (req.has_cancel_running_rpc()) {
      ProcessCancel();
      return;
    }

    if (state_ != State::kIdle) {
      SendError(base::ErrStatus("Session %s is already processing a request",
                                session_id().c_str()));
      return;
    }
    state_ = State::kSyncProcessingRequest;

    if (req.has_init()) {
      ProcessInit(req.init());
      return;
    }
    if (req.has_trace_processor_rpc()) {
      ProcessRpc(req.trace_processor_rpc());
      return;
    }
    SendError(base::ErrStatus("Session %s received unknown request",
                              session_id().c_str()));
  });
}

void SessionImpl::ProcessCancel() {
  switch (state_) {
    case State::kSyncProcessingRequest:
      PERFETTO_FATAL("Already checked in ProcessRequest");
    case State::kIdle:
      // This can happen on a race between us sending a cancel and it being
      // received by whichever thread the callback ends up being run on: don't
      // do anything in this case as we've already sent a terminal response.
      return;
    case State::kWaitingForShardInit:
    case State::kWaitingForShardLoad:
      // Only RPCs can be cancelled.
      SendError(base::ErrStatus(
          "Session %s recieved cancellation in non-cancellable state",
          session_id().c_str()));
      return;
    case State::kWaitingForShardCancelRunningRpc:
      // Once cancellation is sent, the caller should wait for a terminal
      // response and not resend.
      // TODO(lalitm): consider relaxing this and making Cancel just idempotent
      // instead.
      SendError(base::ErrStatus(
          "Session %s recieved cancellation while already cancelled",
          session_id().c_str()));
      return;
    case State::kWaitingForShardRpc:
      break;
  }
  state_ = State::kWaitingForShardCancelRunningRpc;

  SessionShard::Request req;
  req.mutable_cancel_running_rpc();
  for (const std::string& worker_id : active_shards_) {
    SessionShard* shard = shards_.Find(worker_id)->get();
    shard->ProcessRequest(req);
  }
}

void SessionImpl::ProcessInit(const InitRequest& init) {
  if (!traces_.empty()) {
    SendError(base::ErrStatus("Session %s already initialized",
                              session_id().c_str()));
    return;
  }
  state_ = State::kWaitingForShardInit;
  traces_ = init.trace_paths();
  assigner_->IncrementTraceRefcount(traces_);

  SessionShard::Request req;
  req.mutable_init()->set_session_id(session_id());
  for (auto it = shards_.GetIterator(); it; ++it) {
    it.value()->ProcessRequest(req);
    active_shards_.emplace(it.key());
  }
}

void SessionImpl::ProcessRpc(const RpcRequest& rpc) {
  state_ = State::kWaitingForShardRpc;

  SessionShard::Request req;
  *req.mutable_trace_processor_rpc()->mutable_trace_processor_rpc() =
      rpc.trace_processor_rpc();
  for (auto it = shards_.GetIterator(); it; ++it) {
    it.value()->ProcessRequest(req);
    active_shards_.emplace(it.key());
  }
}

void SessionImpl::OnShardResponse(const std::string& worker_id,
                                  const SessionShard::Response& shard_resp) {
  ExecuteOnTaskRunnerIfAlive([this, worker_id, shard_resp]() {
    PERFETTO_DCHECK_THREAD(thread_checker_);
    if (!error_.ok()) {
      return;
    }
    switch (state_) {
      case State::kWaitingForShardInit:
        OnShardInitResponse(worker_id);
        break;
      case State::kWaitingForShardLoad:
        OnShardLoadingResponse(worker_id);
        break;
      case State::kWaitingForShardRpc:
        OnShardRpcResponse(worker_id, shard_resp);
        break;
      case State::kWaitingForShardCancelRunningRpc:
        OnShardCancelRunningRpcResponse(worker_id, shard_resp);
        break;
      case State::kIdle:
      case State::kSyncProcessingRequest:
        PERFETTO_FATAL("Session %s in unexpected state due to shard %s",
                       session_id().c_str(), worker_id.c_str());
    }
  });
}

void SessionImpl::OnShardError(const std::string& worker_id,
                               base::Status status) {
  ExecuteOnTaskRunnerIfAlive([this, worker_id, status]() {
    PERFETTO_DCHECK_THREAD(thread_checker_);
    if (!error_.ok()) {
      return;
    }
    switch (state_) {
      case State::kWaitingForShardInit:
      case State::kWaitingForShardLoad:
      case State::kWaitingForShardRpc:
      case State::kWaitingForShardCancelRunningRpc:
        SendError(std::move(status));
        break;
      case State::kIdle:
      case State::kSyncProcessingRequest:
        PERFETTO_FATAL("Session %s in unexpected state due to shard %s",
                       session_id().c_str(), worker_id.c_str());
    }
  });
}

void SessionImpl::OnShardInitResponse(const std::string& init_worker_id) {
  auto* shard = shards_.Find(init_worker_id);
  PERFETTO_CHECK(shard);
  PERFETTO_CHECK(active_shards_.erase(init_worker_id));
  if (!active_shards_.empty()) {
    return;
  }
  state_ = State::kWaitingForShardLoad;

  base::FlatHashMap<std::string, std::vector<std::string>> sharded_traces;
  for (const auto& trace : traces_) {
    std::string worker_id = assigner_->GetWorkerForTrace(trace);
    sharded_traces[worker_id].emplace_back(trace);
  }
  for (auto it = sharded_traces.GetIterator(); it; ++it) {
    const std::string& worker_id = it.key();
    SessionShard::Request req;
    *req.mutable_set_traces()->mutable_trace_paths() = it.value();
    shards_[worker_id].get()->ProcessRequest(req);
    active_shards_.emplace(it.key());
  }
}

void SessionImpl::OnShardLoadingResponse(const std::string& worker_id) {
  auto* shard = shards_.Find(worker_id);
  PERFETTO_CHECK(shard);
  PERFETTO_CHECK(active_shards_.erase(worker_id));
  if (!active_shards_.empty()) {
    return;
  }

  Response resp;
  resp.mutable_init();
  SendResponse(std::move(resp));
}

void SessionImpl::OnShardRpcResponse(const std::string& worker_id,
                                     const SessionShard::Response& shard_resp) {
  auto* shard = shards_.Find(worker_id);
  PERFETTO_CHECK(shard);

  Response resp;
  *resp.mutable_trace_processor_rpc() = shard_resp.trace_processor_rpc();
  if (shard_resp.has_more()) {
    resp.set_has_more(true);
    SendResponse(std::move(resp));
    return;
  }
  PERFETTO_CHECK(active_shards_.erase(worker_id));
  resp.set_has_more(!active_shards_.empty());
  SendResponse(std::move(resp));
}

void SessionImpl::OnShardCancelRunningRpcResponse(
    const std::string& worker_id,
    const SessionShard::Response& shard_resp) {
  // Shards can continue to send valid response messages while we think they're
  // cancelled due to delays in responding. This is benign and we should just
  // ignore such messages.
  if (shard_resp.has_more()) {
    return;
  }
  PERFETTO_CHECK(active_shards_.erase(worker_id));
  if (!active_shards_.empty()) {
    return;
  }
  Response resp;
  resp.mutable_cancel_running_rpc();
  SendResponse(std::move(resp));
}

void SessionImpl::SendResponse(Response resp) {
  PERFETTO_CHECK(error_.ok());
  PERFETTO_CHECK(state_ != State::kIdle);
  state_ = resp.has_more() ? state_ : State::kIdle;
  callback_.LockAndExecuteIfValid([this, &resp](Session::Callback* callback) {
    callback->OnSessionResponse(session_id(), resp);
  });
}

void SessionImpl::SendError(base::Status status) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_CHECK(error_.ok());
  PERFETTO_CHECK(state_ != State::kIdle);
  error_ = status;
  state_ = State::kIdle;
  shards_.Clear();
  active_shards_.clear();
  callback_.LockAndExecuteIfValid([this, &status](Session::Callback* callback) {
    callback->OnSessionError(session_id(), std::move(status));
  });
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
