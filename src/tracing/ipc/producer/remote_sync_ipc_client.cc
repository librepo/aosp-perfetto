/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/tracing/ipc/producer/remote_sync_ipc_client.h"

#include "perfetto/base/task_runner.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "protos/perfetto/ipc/remote_sync.ipc.h"

namespace perfetto {

RemoteSyncIPCClient::RemoteSyncIPCClient(ipc::Client::ConnArgs conn_args,
                                         OnDisconnectCallback on_disconnect,
                                         base::TaskRunner* task_runner)
    : task_runner_(task_runner),
      ipc_channel_(
          ipc::Client::CreateInstance(std::move(conn_args), task_runner)),
      remote_sync_proxy_(
          new protos::gen::RemoteSyncProxy(this /* event_listener */)),
      on_disconnect_(on_disconnect) {
  ipc_channel_->BindService(remote_sync_proxy_->GetWeakPtr());
  PERFETTO_DCHECK_THREAD(thread_checker_);
}

RemoteSyncIPCClient::~RemoteSyncIPCClient() {}

void RemoteSyncIPCClient::OnConnect() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  connected_ = true;
}

void RemoteSyncIPCClient::OnDisconnect() {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  connected_ = false;

  if (on_disconnect_)
    on_disconnect_();
}

void RemoteSyncIPCClient::SyncClock(const SyncClockRequest& sync_clock_request,
                                    SyncClockCallback callback) {
  PERFETTO_DCHECK_THREAD(thread_checker_);
  if (!connected_) {
    return task_runner_->PostTask([callback]() {
      SyncClockResponse resp;
      callback(resp);
    });
  }

  SyncClockResponse resp;
  ipc::Deferred<protos::gen::SyncClockResponse> async_resp;
  async_resp.Bind([callback](ipc::AsyncResult<SyncClockResponse> resp) {
    callback(*resp);
  });
  remote_sync_proxy_->SyncClock(sync_clock_request, std::move(async_resp), -1);
}

}  // namespace perfetto
