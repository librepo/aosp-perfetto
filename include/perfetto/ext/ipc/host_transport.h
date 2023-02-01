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

#ifndef INCLUDE_PERFETTO_EXT_IPC_HOST_TRANSPORT_H_
#define INCLUDE_PERFETTO_EXT_IPC_HOST_TRANSPORT_H_

#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/ipc/basic_types.h"
#include "perfetto/ext/ipc/client_info.h"

namespace perfetto {
namespace protos {
namespace gen {
class IPCFrame;
}  // namespace gen
}  // namespace protos

namespace ipc {

// Abstraction for hiding the details of communicating with the network. This
// allows swapping out the underlying protocol (by default UnixSocket) for any
// other protocol (e.g. HTTP, Websocket, gRPC, Stubby etc).
class HostTransport {
 public:
  class EventListener {
   public:
    virtual ~EventListener();

    // Called when a full frame has been received from the client and should be
    // processed.
    virtual void OnReceivedFrame(const ClientInfo& client,
                                 base::ScopedFile* received_fd,
                                 const perfetto::protos::gen::IPCFrame&) = 0;

    // Called when the underlying transport has disconnected.
    virtual void OnDisconnect(const ClientInfo& client) = 0;
  };

  virtual ~HostTransport();

  // Should be called by the Host when there is data to send to the client.
  virtual void SendFrame(perfetto::ipc::ClientID,
                         const perfetto::protos::gen::IPCFrame&,
                         int fd = -1) = 0;
};

}  // namespace ipc
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_IPC_HOST_TRANSPORT_H_
