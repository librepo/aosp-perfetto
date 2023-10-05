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

#ifndef SRC_TRACING_IPC_SERVICE_REMOTE_SYNC_IPC_SERVICE_H_
#define SRC_TRACING_IPC_SERVICE_REMOTE_SYNC_IPC_SERVICE_H_

#include <list>

#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/tracing/core/tracing_service.h"

#include "protos/perfetto/ipc/remote_sync.ipc.h"

namespace perfetto {

// Implements the RemoteSync IPC service.
class RemoteSyncIPCService : public protos::gen::RemoteSync {
 public:
  explicit RemoteSyncIPCService(TracingService* core_service);
  ~RemoteSyncIPCService() override = default;

  void SyncClock(const protos::gen::SyncClockRequest&,
                 DeferredSyncClockResponse) override;

 private:
  TracingService* const core_service_;

  // FIXME implement the mapping.
  // Maps IPC clients to ProducerEndpoint instances registered on the
  // |core_service_| business logic.
  // std::map<ipc::ClientID, std::unique_ptr<RemoteProducer>> producers_;

  // List because pointers need to be stable.
  std::list<DeferredSyncClockResponse> pending_syncs_;

  base::WeakPtrFactory<RemoteSyncIPCService> weak_ptr_factory_;  // Keep last.
};

}  // namespace perfetto

#endif  // SRC_TRACING_IPC_SERVICE_REMOTE_SYNC_IPC_SERVICE_H_
