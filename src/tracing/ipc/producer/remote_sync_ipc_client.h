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

#ifndef SRC_TRACING_IPC_PRODUCER_REMOTE_SYNC_IPC_CLIENT_H_
#define SRC_TRACING_IPC_PRODUCER_REMOTE_SYNC_IPC_CLIENT_H_

#include <stdint.h>

#include <set>
#include <vector>

#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/ipc/client.h"
#include "perfetto/ext/ipc/service_proxy.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "perfetto/ext/tracing/core/shared_memory.h"
#include "perfetto/ext/tracing/core/tracing_service.h"
#include "perfetto/ext/tracing/ipc/producer_ipc_client.h"

#include "protos/perfetto/ipc/remote_sync.ipc.h"

namespace perfetto {

namespace base {
class TaskRunner;
}  // namespace base

// Exposes a Service endpoint to Producer(s), proxying all requests through a
// IPC channel to the remote Service. This class is the glue layer between the
// generic Service interface exposed to the clients of the library and the
// actual IPC transport.
class RemoteSyncIPCClient : public ipc::ServiceProxy::EventListener {
 public:
  using SyncClockCallback = std::function<void(const SyncClockResponse&)>;
  using OnDisconnectCallback = std::function<void()>;

  RemoteSyncIPCClient(ipc::Client::ConnArgs,
                      OnDisconnectCallback on_disconnect,
                      base::TaskRunner*);
  ~RemoteSyncIPCClient() override;

  void SyncClock(const SyncClockRequest&, SyncClockCallback callback);

  // ipc::ServiceProxy::EventListener implementation.
  // These methods are invoked by the IPC layer, which knows nothing about
  // tracing, producers and consumers.
  void OnConnect() override;
  void OnDisconnect() override;

 private:
  base::TaskRunner* const task_runner_;

  // The object that owns the client socket and takes care of IPC traffic.
  std::unique_ptr<ipc::Client> ipc_channel_;

  // The proxy interface for the producer port of the service. It is bound
  // to |ipc_channel_| and (de)serializes method invocations over the wire.
  std::unique_ptr<protos::gen::RemoteSyncProxy> remote_sync_proxy_;

  OnDisconnectCallback on_disconnect_;
  bool connected_ = false;
  base::WeakPtrFactory<RemoteSyncIPCClient> weak_factory_{this};
  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace perfetto

#endif  // SRC_TRACING_IPC_PRODUCER_REMOTE_SYNC_IPC_CLIENT_H_
