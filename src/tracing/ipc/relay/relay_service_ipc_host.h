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

#ifndef SRC_TRACING_IPC_RELAY_RELAY_SERVICE_IPC_HOST_H_
#define SRC_TRACING_IPC_RELAY_RELAY_SERVICE_IPC_HOST_H_

#include <map>
#include <memory>
#include <unordered_set>

#include "perfetto/base/export.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/ipc/basic_types.h"
#include "src/ipc/buffered_frame_deserializer.h"

namespace perfetto {
namespace base {
class TaskRunner;
}  // namespace base.

namespace ipc {
class Host;
}  // namespace ipc

// A class for relaying the producer data between the local producers and the
// remote tracing service.
class PERFETTO_EXPORT_COMPONENT RelayServiceIPCHost
    : public base::UnixSocket::EventListener {
 public:
  static std::unique_ptr<RelayServiceIPCHost> CreateInstance(base::TaskRunner*);
  explicit RelayServiceIPCHost(base::TaskRunner* task_runner);
  ~RelayServiceIPCHost() override = default;

  // Starts the service relay that forwards messages between the
  // |producer_socket_name| and |relay_socket_name| ports.
  bool Start(const char* producer_socket_name, const char* relay_socket_name);

 private:
  // TODO this is a copy from ipc::HostImpl. Refactor to reuse.
  struct ClientConnection {
    ~ClientConnection() = default;
    ipc::ClientID id;
    std::unique_ptr<base::UnixSocket> sock;
    ipc::BufferedFrameDeserializer frame_deserializer;
    base::ScopedFile received_fd;
  };

  RelayServiceIPCHost(const RelayServiceIPCHost&) = delete;
  RelayServiceIPCHost& operator=(const RelayServiceIPCHost&) = delete;

  // UnixSocket::EventListener implementation.
  void OnNewIncomingConnection(base::UnixSocket*,
                               std::unique_ptr<base::UnixSocket>) override;
  void OnConnect(base::UnixSocket* self, bool connected) override;
  void OnDisconnect(base::UnixSocket* self) override;
  void OnDataAvailable(base::UnixSocket* self) override;

  // Private helper methods.
  void TryConnect(ipc::ClientID client_id);
  void Disconnect(ipc::ClientID client_id);
  void OnIPCFrameReceived(std::unique_ptr<ipc::Frame>,
                          ClientConnection* from_conn,
                          ClientConnection* to_conn);

  base::TaskRunner* const task_runner_ = nullptr;

  // The local producer port. Works in the IPC host mode for the connected
  // clients.
  std::unique_ptr<base::UnixSocket> producer_socket_;

  // Keeps the state of producers connected from the producer socket.
  std::map<base::UnixSocket*, std::unique_ptr<ClientConnection>>
      producer_conns_;
  std::map<ipc::ClientID, ClientConnection*> producer_conns_by_id_;

  std::string relay_socket_name_;

  // Keeps the state of relay connections to the remote service.
  std::map<base::UnixSocket*, std::unique_ptr<ClientConnection>> relay_conns_;
  std::map<ipc::ClientID, ClientConnection*> relay_conns_by_id_;

  // The client ID identifies a pair of the producer socket and the relay
  // socket.
  ipc::ClientID last_client_id_ = 0;
};

}  // namespace perfetto

#endif  // SRC_TRACING_IPC_RELAY_RELAY_SERVICE_IPC_HOST_H_
