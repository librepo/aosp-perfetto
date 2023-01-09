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

#include "src/trace_processor/cloud/session_shard_impl.h"

#include <memory>
#include <string>
#include <utility>

#include "perfetto/base/compiler.h"
#include "perfetto/base/status.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "protos/perfetto/trace_processor/cloud/rpc.gen.h"
#include "protos/perfetto/trace_processor/cloud/session_shard.gen.h"
#include "protos/perfetto/trace_processor/trace_processor.gen.h"
#include "src/trace_processor/cloud/in_process_handle.h"
#include "src/trace_processor/cloud/trace_processor_handle.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

SessionShardImpl::SessionShardImpl(
    base::TaskRunner* task_runner,
    Environment* environment,
    std::string worker_id,
    base::ThreadSafeWeakPtr<SessionShard::Callback> callback)
    : SessionShard(std::move(worker_id)),
      TaskRunnerExecutor(task_runner),
      task_runner_(task_runner),
      environment_(environment),
      callback_(std::move(callback)) {
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
  BindWeakCallback(weak_ptr_factory_.GetWeakPtr());
}

void SessionShardImpl::ProcessRequest(const Request& req) {
  ExecuteOnTaskRunnerIfAlive([this, req] {
    PERFETTO_DCHECK_THREAD(thread_checker_);

    // |kSyncProcessingRequest| is a temporary state which should only be active
    // within processing of a single request and so should never be seen outside
    // on the entry of a new request.
    PERFETTO_CHECK(state_ != State::kSyncProcessingRequest);

    if (!error_.ok()) {
      callback_.LockAndExecuteIfValid([this](SessionShard::Callback* callback) {
        callback->OnShardError(
            worker_id(),
            base::ErrStatus(
                "Shard in worker %s permanently failed. Previous error: %s",
                worker_id().c_str(), error_.c_message()));
      });
      return;
    }

    // Allow processing cancellation even while we are not idle.
    if (req.has_cancel_running_rpc()) {
      ProcessCancelRunningRpc();
      return;
    }

    if (state_ != State::kIdle) {
      SendError(base::ErrStatus("Shard %s is already processing a request",
                                session_id_.c_str()));
      return;
    }
    state_ = State::kSyncProcessingRequest;

    if (req.has_init()) {
      ProcessInit(req.init());
      return;
    }
    if (req.has_set_traces()) {
      ProcessSetTraces(req.set_traces());
      return;
    }
    if (req.has_trace_processor_rpc()) {
      ProcessRpc(req.trace_processor_rpc());
      return;
    }
    SendError(base::ErrStatus("Shard in worker %s received unknown request",
                              worker_id().c_str()));
  });
}

void SessionShardImpl::ProcessCancelRunningRpc() {
  switch (state_) {
    case State::kSyncProcessingRequest:
      PERFETTO_FATAL("Already checked in ProcessRequest");
    case State::kIdle:
      // This can happen on a race between us sending a cancel and it being
      // received by whichever thread the callback ends up being run on: don't
      // do anything in this case as we've already sent a terminal response.
      return;
    case State::kWaitingForHandleLoad:
      // Only RPCs can be cancelled.
      SendError(base::ErrStatus(
          "Shard %s recieved cancellation in non-cancellable state",
          worker_id().c_str()));
      return;
    case State::kWaitingForHandleCancelRunningRpc:
      // Once cancellation is sent, the caller should wait for a terminal
      // response and not resend.
      // TODO(lalitm): consider relaxing this and making Cancel just idempotent
      // instead.
      SendError(base::ErrStatus(
          "Shard %s recieved cancellation while already cancelled",
          worker_id().c_str()));
      return;
    case State::kWaitingForHandleRpc:
      break;
  }
  state_ = State::kWaitingForHandleCancelRunningRpc;

  for (const std::string& trace_path : active_handles_) {
    TraceProcessorHandle* handle = handles_.Find(trace_path)->handle.get();
    handle->CancelRunningRpc();
  }
}

void SessionShardImpl::ProcessInit(const InitRequest& init) {
  session_id_ = init.session_id();

  Response resp;
  resp.mutable_init();
  SendResponse(std::move(resp));
}

void SessionShardImpl::ProcessSetTraces(const SetTracesRequest& req) {
  if (session_id_.empty()) {
    SendError(base::ErrStatus("Shard is not initialized"));
    return;
  }

  // TODO(lalitm): add support for when we have traces already loaded in this
  // shard (i.e. we are rebalancing between the shards).
  PERFETTO_CHECK(handles_.size() == 0);

  if (req.trace_paths().empty()) {
    Response resp;
    resp.mutable_set_traces();
    SendResponse(std::move(resp));
    return;
  }
  state_ = State::kWaitingForHandleLoad;

  for (const std::string& trace : req.trace_paths()) {
    HandleWrapper wrapper;
    wrapper.handle.reset(
        new InProcessHandle(task_runner_, environment_, trace, this));
    wrapper.file_reader = environment_->ReadFile(trace, this);
    if (!wrapper.file_reader) {
      SendError(base::ErrStatus("Shard in worker %s failed to open file %s",
                                worker_id().c_str(), trace.c_str()));
      return;
    }

    auto it_and_inserted = handles_.Insert(trace, std::move(wrapper));
    PERFETTO_CHECK(it_and_inserted.second);
    it_and_inserted.first->file_reader->ReadNext();
    active_handles_.insert(trace);
  }
}

void SessionShardImpl::ProcessRpc(const RpcRequest& req) {
  if (session_id_.empty()) {
    SendError(base::ErrStatus("Shard is not initialized"));
    return;
  }
  if (handles_.size() == 0) {
    Response resp;
    resp.mutable_trace_processor_rpc();
    SendResponse(std::move(resp));
    return;
  }
  state_ = State::kWaitingForHandleRpc;

  for (auto it = handles_.GetIterator(); it; ++it) {
    it.value().handle->ProcessRequest(req.trace_processor_rpc());
    active_handles_.insert(it.key());
  }
}

void SessionShardImpl::OnFileRead(const std::string& path, std::string data) {
  ExecuteOnTaskRunnerIfAlive([this, path, data]() {
    PERFETTO_DCHECK_THREAD(thread_checker_);
    if (!error_.ok()) {
      return;
    }

    auto* wrapper = handles_.Find(path);
    PERFETTO_CHECK(wrapper);
    PERFETTO_CHECK(state_ == State::kWaitingForHandleLoad);

    if (data.empty()) {
      protos::gen::TraceProcessorRpc rpc;
      rpc.set_request(protos::gen::TraceProcessorRpc::TPM_FINALIZE_TRACE_DATA);
      wrapper->handle->ProcessRequest(rpc);
      return;
    }

    protos::gen::TraceProcessorRpc rpc;
    rpc.set_request(protos::gen::TraceProcessorRpc::TPM_APPEND_TRACE_DATA);
    rpc.set_append_trace_data(std::move(data));
    wrapper->handle->ProcessRequest(rpc);
  });
}

void SessionShardImpl::OnFileReaderError(base::Status status) {
  ExecuteOnTaskRunnerIfAlive([this, status]() {
    PERFETTO_DCHECK_THREAD(thread_checker_);
    if (!error_.ok()) {
      return;
    }
    PERFETTO_CHECK(state_ == State::kWaitingForHandleLoad);
    SendError(std::move(status));
  });
}

void SessionShardImpl::OnHandleResponse(const std::string& path,
                                        const TraceProcessorRpc& response,
                                        bool has_more) {
  ExecuteOnTaskRunnerIfAlive([this, path, response, has_more]() {
    PERFETTO_DCHECK_THREAD(thread_checker_);
    if (!error_.ok()) {
      return;
    }
    switch (state_) {
      case State::kWaitingForHandleLoad:
        PERFETTO_CHECK(!has_more);
        OnHandleLoadingResponse(path, response);
        break;
      case State::kWaitingForHandleRpc:
        OnHandleRpcResponse(path, response, has_more);
        break;
      case State::kWaitingForHandleCancelRunningRpc:
        OnHandleCancelRunningRpcResponse(path, has_more);
        break;
      case State::kIdle:
      case State::kSyncProcessingRequest:
        PERFETTO_FATAL("Shard in worker %s in unexpected state due to trace %s",
                       worker_id().c_str(), path.c_str());
    }
  });
}

void SessionShardImpl::OnHandleError(const std::string& path,
                                     base::Status status) {
  ExecuteOnTaskRunnerIfAlive([this, path, status]() {
    if (!error_.ok()) {
      return;
    }
    SendError(std::move(status));
  });
}

void SessionShardImpl::OnHandleCancelRunningRpc(const std::string& path) {
  ExecuteOnTaskRunnerIfAlive([this, path]() {
    if (!error_.ok()) {
      return;
    }
    // Receiving a real cancel message is the same as receiving a message
    // while cancelled: just treat it in the same way.
    OnHandleCancelRunningRpcResponse(path, false);
  });
}

void SessionShardImpl::OnHandleLoadingResponse(
    const std::string& path,
    const TraceProcessorRpc& rpc_response) {
  auto* wrapper = handles_.Find(path);
  PERFETTO_CHECK(wrapper);
  if (rpc_response.response() == TraceProcessorRpc::TPM_APPEND_TRACE_DATA) {
    wrapper->file_reader->ReadNext();
    return;
  }

  PERFETTO_CHECK(rpc_response.response() ==
                 TraceProcessorRpc::TPM_FINALIZE_TRACE_DATA);
  PERFETTO_CHECK(active_handles_.erase(path));
  wrapper->file_reader.reset();
  if (!active_handles_.empty()) {
    return;
  }
  Response response;
  response.mutable_set_traces();
  SendResponse(std::move(response));
}

void SessionShardImpl::OnHandleRpcResponse(const std::string& path,
                                           const TraceProcessorRpc& rpc_resp,
                                           bool has_more) {
  Response trace_data_resp;
  auto* rpc = trace_data_resp.mutable_trace_processor_rpc();
  *rpc->mutable_trace_data() = rpc_resp;
  rpc->set_trace_path(path);
  trace_data_resp.set_has_more(true);
  SendResponse(std::move(trace_data_resp));
  if (has_more) {
    return;
  }

  PERFETTO_CHECK(active_handles_.erase(path));
  Response trace_complete_resp;
  auto* complete_rpc = trace_complete_resp.mutable_trace_processor_rpc();
  complete_rpc->mutable_trace_complete();
  complete_rpc->set_trace_path(path);
  trace_complete_resp.set_has_more(!active_handles_.empty());
  SendResponse(std::move(trace_complete_resp));
}

void SessionShardImpl::OnHandleCancelRunningRpcResponse(const std::string& path,
                                                        bool has_more) {
  // Handles can continue to send valid response messages while we think
  // they're cancelled due to delays in responding. This is benign and we
  // should just ignore such messages.
  if (has_more) {
    return;
  }
  PERFETTO_CHECK(active_handles_.erase(path));
  if (!active_handles_.empty()) {
    return;
  }
  Response resp;
  resp.mutable_cancel();
  SendResponse(std::move(resp));
}

void SessionShardImpl::SendResponse(Response resp) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_CHECK(error_.ok());
  PERFETTO_CHECK(state_ != State::kIdle);
  state_ = resp.has_more() ? state_ : State::kIdle;
  callback_.LockAndExecuteIfValid(
      [this, &resp](SessionShard::Callback* callback) {
        callback->OnShardResponse(worker_id(), resp);
      });
}

void SessionShardImpl::SendError(base::Status status) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  PERFETTO_CHECK(error_.ok());
  PERFETTO_CHECK(state_ != State::kIdle);
  error_ = status;
  state_ = State::kIdle;
  active_handles_.clear();
  handles_.Clear();
  callback_.LockAndExecuteIfValid(
      [this, &status](SessionShard::Callback* callback) {
        callback->OnShardError(worker_id(), std::move(status));
      });
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto
