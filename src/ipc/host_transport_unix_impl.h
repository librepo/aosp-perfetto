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

#ifndef SRC_IPC_HOST_TRANSPORT_UNIX_IMPL_H_
#define SRC_IPC_HOST_TRANSPORT_UNIX_IMPL_H_

#include <map>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/ipc/host_transport.h"
#include "src/ipc/buffered_frame_deserializer.h"

namespace perfetto {
namespace ipc {

// Listen on the UnixSocket for incoming requests (from Client instances) and
// dispatches their requests to the listener (essnetially always HostImpl).
class HostTransportUnixImpl : public HostTransport,
                              public base::UnixSocket::EventListener {
 public:
  HostTransportUnixImpl(base::ScopedSocketHandle socket_fd,
                        base::TaskRunner* task_runner,
                        HostTransport::EventListener* listener);
  HostTransportUnixImpl(const char* socket_name,
                        base::TaskRunner* task_runner,
                        HostTransport::EventListener* listener);
  HostTransportUnixImpl(base::TaskRunner* task_runner,
                        HostTransport::EventListener* listener);

  // ipc::HostTransport implementation.
  void SendFrame(perfetto::ipc::ClientID,
                 const perfetto::protos::gen::IPCFrame&,
                 int fd = -1) override;

  // base::UnixSocket::EventListener implementation.
  void OnNewIncomingConnection(base::UnixSocket*,
                               std::unique_ptr<base::UnixSocket>) override;
  void OnDisconnect(base::UnixSocket*) override;
  void OnDataAvailable(base::UnixSocket*) override;

  // For HostImpl::AdoptConnectedSocket_Fuchsia.
  //
  // TODO(lalitm): Fuchsia should really handle this at the HostTransport level
  // rather than at the Host level. This is only going through both for legacy
  // reasons (i.e. ).
  void AdoptConnectedSocket_Fuchsia(base::ScopedSocketHandle,
                                    std::function<bool(int)> send_fd_cb);

  const base::UnixSocket* sock() const { return sock_.get(); }

 private:
  struct ClientConnection {
    ~ClientConnection();
    ClientID id;
    std::unique_ptr<base::UnixSocket> sock;
    BufferedFrameDeserializer frame_deserializer;
    base::ScopedFile received_fd;
    std::function<bool(int)> send_fd_cb_fuchsia;
  };

  static void SendFrame(ClientConnection*, const Frame&, int fd);

  base::TaskRunner* const task_runner_;
  std::unique_ptr<base::UnixSocket> sock_;  // The listening socket.
  ClientID last_client_id_ = 0;
  std::map<ClientID, std::unique_ptr<ClientConnection>> clients_;
  std::map<base::UnixSocket*, ClientConnection*> clients_by_socket_;
  PERFETTO_THREAD_CHECKER(thread_checker_)
  HostTransport::EventListener* listener_ = nullptr;
};

}  // namespace ipc
}  // namespace perfetto

#endif  // SRC_IPC_HOST_TRANSPORT_UNIX_IMPL_H_
