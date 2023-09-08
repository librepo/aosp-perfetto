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

#include "src/traced/relay/relay_service.h"
#include <memory>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/ipc/basic_types.h"
#include "protos/perfetto/ipc/wire_protocol.gen.h"
#include "src/ipc/buffered_frame_deserializer.h"
#include "src/traced/relay/socket_relay_handler.h"

using ::perfetto::protos::gen::IPCFrame;

namespace perfetto {
namespace {

std::string CreateSetPeerIdentityRequest(pid_t pid, uid_t uid) {
  IPCFrame ipc_frame;

  ipc_frame.set_request_id(0);
  auto* set_peer_identity = ipc_frame.mutable_set_peer_identity();
  set_peer_identity->set_pid(pid);
  set_peer_identity->set_uid(static_cast<int32_t>(uid));

  return ipc::BufferedFrameDeserializer::Serialize(ipc_frame);
}
}  // namespace

// static
std::unique_ptr<RelayService> RelayService::CreateInstance(
    base::TaskRunner* task_runner) {
  return std::make_unique<RelayService>(task_runner);
}

RelayService::RelayService(base::TaskRunner* task_runner)
    : task_runner_(task_runner),
      socket_relay_handler_(SocketRelayHandler::Create()) {}

bool RelayService::Start(const char* producer_socket_name,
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

  // Preallocated connection.
  for (auto i = 0u; i < kPreallocConns; i++)
    AllocRelayConnection();

  return producer_socket_listening;
}

void RelayService::OnNewIncomingConnection(
    base::UnixSocket* listen_socket,
    std::unique_ptr<base::UnixSocket> client_conn) {
  PERFETTO_DCHECK(listen_socket == producer_socket_.get());

  // Regardless of whether we have preallocated connections, we need to create
  // one for the incoming connection.
  AllocRelayConnection();

  // Buffer the SetPeerIdentity request using |client_conn|;
  auto req = CreateSetPeerIdentityRequest(client_conn->peer_pid_linux(),
                                          client_conn->peer_uid_posix());
  SocketRelayHandler::SocketWithBuffer prod, relay;
  PERFETTO_CHECK(prod.buffer_size() >= req.size());
  memcpy(prod.buffer_begin(), req.data(), req.size());
  prod.OnBufferAppended(req.size());

  // Shut down all callbacks associated with the socket in preparation for the
  // handover to |socket_relay_handler_|.
  prod.sock = client_conn->ReleaseSocket();
  auto new_socket_pair =
      std::make_unique<SocketPair>(std::move(prod), std::move(relay));

  if (!prealloc_conns_.empty()) {
    // Here is a preallocated connection to satisfy the incoming request.
    new_socket_pair->second.sock = std::move(prealloc_conns_[0]);
    prealloc_conns_.erase(prealloc_conns_.begin());
    socket_relay_handler_.AddSocketPair(std::move(new_socket_pair));
    return;
  }

  PERFETTO_DCHECK(connecting_relay_conns_.size() ==
                  kPreallocConns + pending_socket_pairs_.size());
  pending_socket_pairs_.push_back(std::move(new_socket_pair));
}

void RelayService::OnConnect(base::UnixSocket* self, bool connected) {
  // This only happens for |relay_socket_| after the connection to the host
  // service is established.
  auto it = std::find_if(connecting_relay_conns_.begin(),
                         connecting_relay_conns_.end(),
                         [&](const std::unique_ptr<base::UnixSocket>& item) {
                           return item.get() == self;
                         });
  std::unique_ptr<base::UnixSocket> self_holder;
  if (it != connecting_relay_conns_.end()) {
    self_holder = std::move(*it);
    connecting_relay_conns_.erase(it);
  }

  if (!connected) {
    // Retry the connection to the host tracing service.
    PERFETTO_PLOG("Failed to connect to the relay socket");
    task_runner_->PostDelayedTask(
        std::bind(&RelayService::AllocRelayConnection, this),
        /*delay_ms=*/1000);  // TODO Implement backoff on reconnection.
    return;
  }

  if (pending_socket_pairs_.empty()) {
    prealloc_conns_.emplace_back(self->ReleaseSocket());
    return;
  }

  // Pair with a producer connection and handover to |socket_relay_handler_|.
  auto pair = std::move(pending_socket_pairs_[0]);
  pending_socket_pairs_.erase(pending_socket_pairs_.begin());
  pair->second.sock = self->ReleaseSocket();

  socket_relay_handler_.AddSocketPair(std::move(pair));
}

void RelayService::OnDisconnect(base::UnixSocket*) {
  PERFETTO_DFATAL("Should be unreachable.");
}

void RelayService::OnDataAvailable(base::UnixSocket*) {
  PERFETTO_DFATAL("Should be unreachable.");
}

void RelayService::AllocRelayConnection() {
  auto sock_family = base::GetSockFamily(relay_socket_name_.c_str());
  auto relay_conn =
      base::UnixSocket::Connect(relay_socket_name_, this, task_runner_,
                                sock_family, base::SockType::kStream);
  connecting_relay_conns_.push_back(std::move(relay_conn));
}

}  // namespace perfetto
