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

#include "src/tracing/ipc/service/relay_ipc_service.h"

#include <time.h>
#include <ctime>
#include <utility>

#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/ext/ipc/service.h"
#include "perfetto/ext/tracing/core/tracing_service.h"
#include "perfetto/tracing/core/forward_decls.h"

namespace perfetto {

RelayIPCService::RelayIPCService(TracingService* core_service)
    : core_service_(core_service), weak_ptr_factory_(this) {}

TracingService::RelayEndpoint* RelayIPCService::GetRelayEndpoint(
    base::MachineIDHash machine_id_hash) {
  auto* endpoint = relay_endpoints_.Find(machine_id_hash);
  if (!endpoint)
    return nullptr;
  return endpoint->get();
}

void RelayIPCService::OnClientDisconnected() {
  // FIXME clear clock sync params in the core service.
  auto machine_id_hash = ipc::Service::client_info().machine_id_hash();
  auto* endpoint = GetRelayEndpoint(machine_id_hash);
  if (!endpoint) {
    PERFETTO_DLOG("Relay endpoint (hash=%lu) already disconnected ",
                  machine_id_hash);
    return;
  }

  endpoint->Disconnect();
  relay_endpoints_.Erase(machine_id_hash);
}

void RelayIPCService::SyncClock(const protos::gen::SyncClockRequest& req,
                                DeferredSyncClockResponse resp) {
  // Snapshot local clocks first.
  RelayIPCService::ClockSnapshots snapshots;
  timespec local_clock;

  // Then handle this request.
  sync_clock_request_.reserve(req.clocks().size());
  auto clear_sync_request =
      base::OnScopeExit([&]() { sync_clock_request_.clear(); });

  for (const auto& clock : req.clocks()) {
    if (clock_gettime(static_cast<clockid_t>(clock.clock_id()), &local_clock) ==
        -1) {
      PERFETTO_DLOG("clock_gettime failed for clock %d", clock.clock_id());
      continue;
    }
    uint64_t local_ts =
        static_cast<uint64_t>(base::FromPosixTimespec(local_clock).count());
    sync_clock_request_.emplace_back(clock.clock_id(), clock.client_timestamp(),
                                     local_ts);
  }

  // Send the response to client to reduce RTT.
  auto async_resp = ipc::AsyncResult<protos::gen::SyncClockResponse>::Create();
  async_resp->set_acked(true);
  resp.Resolve(std::move(async_resp));

  // Handle the request in the core service.
  auto machine_id_hash = ipc::Service::client_info().machine_id_hash();
  auto* endpoint = GetRelayEndpoint(machine_id_hash);
  if (!endpoint) {
    auto ep = core_service_->ConnectRelayClient(machine_id_hash);
    endpoint = ep.get();
    relay_endpoints_.Insert(machine_id_hash, std::move(ep));
  }

  RelayEndpoint::SyncMode mode = req.phase() == SyncClockRequest::PING
                                     ? RelayEndpoint::SyncMode::PING
                                     : RelayEndpoint::SyncMode::UPDATE;
  endpoint->SyncClocks(mode, sync_clock_request_);
}
}  // namespace perfetto
