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

#include "src/tracing/ipc/service/remote_sync_ipc_service.h"
#include "perfetto/ext/ipc/service.h"
#include "perfetto/ext/tracing/core/tracing_service.h"

namespace perfetto {
RemoteSyncIPCService::RemoteSyncIPCService(TracingService* core_service)
    : core_service_(core_service), weak_ptr_factory_(this) {}

void RemoteSyncIPCService::SyncClock(const protos::gen::SyncClockRequest& req,
                                     DeferredSyncClockResponse resp) {
  auto& client_info = ipc::Service::client_info();
  PERFETTO_LOG("Received SyncClock: machine_id_hash: %lu",
               client_info.machine_id_hash());
  for (const auto& clock : req.clocks()) {
    PERFETTO_LOG("Clock %u, ts: %lu", clock.clock_id(),
                 clock.client_timestamp());
  }

  auto async_resp = ipc::AsyncResult<protos::gen::SyncClockResponse>::Create();
  async_resp->set_acked(true);
  resp.Resolve(std::move(async_resp));

  // TODO(chinglinyu): calculate clock offsets.
  TracingService::RemoteClockOffset offsets;
  core_service_->UpdateRemoteClockOffset(client_info.machine_id_hash(),
                                         offsets);
}
}  // namespace perfetto
