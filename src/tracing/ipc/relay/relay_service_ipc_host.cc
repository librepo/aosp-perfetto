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

#include "src/tracing/ipc/relay/relay_service_ipc_host.h"
#include <memory>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/ipc/basic_types.h"
#include "protos/perfetto/ipc/wire_protocol.gen.h"
#include "src/ipc/buffered_frame_deserializer.h"

using ::perfetto::protos::gen::IPCFrame;

namespace perfetto {
namespace {
constexpr uint32_t kDefaultIpcTxTimeoutMs = 10000;
}

// static
std::unique_ptr<RelayServiceIPCHost> RelayServiceIPCHost::CreateInstance(
    base::TaskRunner* task_runner) {
  return std::make_unique<RelayServiceIPCHost>(task_runner);
}

RelayServiceIPCHost::RelayServiceIPCHost(base::TaskRunner* task_runner)
    : task_runner_(task_runner) {}

bool RelayServiceIPCHost::Start(const char* producer_socket_name,
                                const char* relay_socket_name) {
  auto sock_family = base::GetSockFamily(producer_socket_name);
  producer_socket_ =
      base::UnixSocket::Listen(producer_socket_name, this, task_runner_,
                               sock_family, base::SockType::kStream);
  bool producer_socket_listening =
      producer_socket_ && producer_socket_->is_listening();
  if (!producer_socket_listening) {
    PERFETTO_PLOG("Failed to listen on the producer socket socket");
    producer_socket_.reset();
  }

  // Save |relay_socket_name| for opening new client connection to remote
  // service when a local producer connects.
  relay_socket_name_ = relay_socket_name;

  return producer_socket_listening;
}

void RelayServiceIPCHost::OnNewIncomingConnection(
    base::UnixSocket* listen_socket,
    std::unique_ptr<base::UnixSocket> client_conn) {
  PERFETTO_DCHECK(listen_socket == producer_socket_.get());

  auto client_id = last_client_id_++;

  std::unique_ptr<ClientConnection> client(new ClientConnection());
  client->sock = std::move(client_conn);
  client->sock->SetTxTimeout(kDefaultIpcTxTimeoutMs);
  client->client_id = client_id;
  producer_conns_by_id_[client_id] = client.get();
  producer_conns_[client->sock.get()] = std::move(client);

  TryConnect(client_id);
}

void RelayServiceIPCHost::OnConnect(base::UnixSocket* self, bool connected) {
  // This only happens for |relay_socket_| after the connection to the host
  // service is established.
  auto& relay_conn = relay_conns_[self];
  auto client_id = relay_conn->client_id;
  if (!connected) {
    // Retry the connection to the host tracing service.
    PERFETTO_PLOG("Failed to connect to the relay socket");
    task_runner_->PostDelayedTask(
        [this, client_id] { this->TryConnect(client_id); },
        /*delay_ms=*/1000);  // TODO Implement backoff on reconnection.
    return;
  }

  auto* producer_conn = producer_conns_by_id_[client_id];
  if (!SendPeerIdentity(*producer_conn, *relay_conn.get()))
    Disconnect(client_id);
}

void RelayServiceIPCHost::OnDisconnect(base::UnixSocket* self) {
  // This can be from |producer_socket_| or |relay_socket_|.
  auto it_producer = producer_conns_.find(self);
  auto it_relay = relay_conns_.find(self);
  ClientID client_id = 0;
  if (it_producer != producer_conns_.end()) {
    client_id = it_producer->second->client_id;
  } else if (it_relay != relay_conns_.end()) {
    client_id = it_relay->second->client_id;
  } else {
    PERFETTO_FATAL("Unexpected disconnect of socket: %p",
                   static_cast<void*>(self));
  }

  Disconnect(client_id);
}

void RelayServiceIPCHost::OnDataAvailable(base::UnixSocket* self) {
  // This can be from |producer_socket_| or |relay_socket_|. Forward the data to
  // the counterpart.
  ClientConnection* from_conn = nullptr;
  ClientConnection* to_conn = nullptr;
  ClientID client_id = 0;

  if (producer_conns_.find(self) != producer_conns_.end()) {
    // Received data from a local producer.
    from_conn = producer_conns_[self].get();
    client_id = from_conn->client_id;
    if (relay_conns_by_id_.find(client_id) != relay_conns_by_id_.end())
      to_conn = relay_conns_by_id_[client_id];
  } else if (relay_conns_.find(self) != relay_conns_.end()) {
    // Received data from a relay connection.
    from_conn = relay_conns_[self].get();
    client_id = from_conn->client_id;
    if (producer_conns_by_id_.find(client_id) != producer_conns_by_id_.end())
      to_conn = producer_conns_by_id_[client_id];
  } else {
    PERFETTO_FATAL("Received data from an unknow connection");
  }

  if (!to_conn) {
    // If |to_conn| is connecting, don't read from the IPC channel. Wait until
    // OnDataAvailable() is called again after |to_conn| is set up.
    Disconnect(from_conn->client_id);
    return;
  }

  // Connecting to the relay connection. Don't drain from the local producer
  // connection and wait until we can.
  if (!to_conn->sock->is_connected())
    return;

  size_t rsize;
  uint8_t buf[ipc::kIPCBufferSize];
  do {
    base::ScopedFile fd;
    rsize = from_conn->sock->Receive(buf, sizeof(buf), &fd);
    if (fd) {
      PERFETTO_DCHECK(!from_conn->received_fd);
      from_conn->received_fd = std::move(fd);
    }
    if (!rsize && !base::IsAgain(errno))
      return Disconnect(from_conn->client_id);

    if (!to_conn->sock->Send(reinterpret_cast<void*>(buf), rsize,
                             /*send_fd=*/-1))
      return Disconnect(from_conn->client_id);

  } while (rsize > 0);
}

void RelayServiceIPCHost::TryConnect(ClientID client_id) {
  // Connect to |relay_socket_| and associate the connected socket with
  // |client_socket|.
  auto sock_family = base::GetSockFamily(relay_socket_name_.c_str());
  auto relay_conn =
      base::UnixSocket::Connect(relay_socket_name_, this, task_runner_,
                                sock_family, base::SockType::kStream);

  std::unique_ptr<ClientConnection> relay(new ClientConnection());
  relay->client_id = client_id;
  relay->sock = std::move(relay_conn);
  relay->sock->SetTxTimeout(kDefaultIpcTxTimeoutMs);
  relay_conns_by_id_[client_id] = relay.get();
  relay_conns_[relay->sock.get()] = std::move(relay);
}

void RelayServiceIPCHost::Disconnect(ClientID client_id) {
  // Remove the producer connection.
  auto producer_conn = producer_conns_by_id_.find(client_id);
  if (producer_conn != producer_conns_by_id_.end()) {
    auto* socket = producer_conn->second->sock.get();
    producer_conns_by_id_.erase(producer_conn);
    auto it = producer_conns_.find(socket);
    PERFETTO_DCHECK(it != producer_conns_.end());
    producer_conns_.erase(it);
  }

  // Remove the relay connection.
  auto relay_conn = relay_conns_by_id_.find(client_id);
  if (relay_conn != relay_conns_by_id_.end()) {
    auto* socket = relay_conn->second->sock.get();
    relay_conns_by_id_.erase(relay_conn);
    auto it = relay_conns_.find(socket);
    PERFETTO_DCHECK(it != relay_conns_.end());
    relay_conns_.erase(it);
  }
}

bool RelayServiceIPCHost::SendPeerIdentity(
    const ClientConnection& producer_conn,
    ClientConnection& relay_conn) {
  auto& producer_sock = producer_conn.sock;
  IPCFrame ipc_frame;
  ipc_frame.set_request_id(0);
  IPCFrame::SetPeerIdentify* set_peer_identity =
      ipc_frame.mutable_set_peer_identity();
  set_peer_identity->set_pid(producer_sock->peer_pid_linux());
  set_peer_identity->set_uid(
      static_cast<int32_t>(producer_sock->peer_uid_posix()));

  auto ipc_frame_serialized =
      ipc::BufferedFrameDeserializer::Serialize(ipc_frame);
  return relay_conn.sock->Send(ipc_frame_serialized.data(),
                               ipc_frame_serialized.size(), -1);
}

}  // namespace perfetto
