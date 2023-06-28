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

#ifndef SRC_TRACED_RELAY_RELAY_SERVICE_H_
#define SRC_TRACED_RELAY_RELAY_SERVICE_H_

#include <map>
#include <memory>
#include <unordered_set>

#include "perfetto/base/export.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/unix_socket.h"
#include "perfetto/ext/ipc/basic_types.h"
#include "src/traced/relay/socket_relay_handler.h"

namespace perfetto {
namespace base {
class TaskRunner;
}  // namespace base.

namespace ipc {
class Host;
}  // namespace ipc

// A class for relaying the producer data between the local producers and the
// remote tracing service.
class PERFETTO_EXPORT_COMPONENT RelayService
    : public base::UnixSocket::EventListener {
 public:
  using SocketPair = SocketRelayHandler::SocketPair;

  static std::unique_ptr<RelayService> CreateInstance(base::TaskRunner*);
  explicit RelayService(base::TaskRunner* task_runner);
  ~RelayService() override = default;

  // Starts the service relay that forwards messages between the
  // |producer_socket_name| and |relay_socket_name| ports.
  bool Start(const char* producer_socket_name, const char* relay_socket_name);

 private:
  RelayService(const RelayService&) = delete;
  RelayService& operator=(const RelayService&) = delete;

  // UnixSocket::EventListener implementation.
  void OnNewIncomingConnection(base::UnixSocket*,
                               std::unique_ptr<base::UnixSocket>) override;
  void OnConnect(base::UnixSocket* self, bool connected) override;
  void OnDisconnect(base::UnixSocket* self) override;
  void OnDataAvailable(base::UnixSocket* self) override;

  void AllocRelayConnection();

  base::TaskRunner* const task_runner_ = nullptr;

  // The local producer port. Works in the IPC host mode for the connected
  // clients.
  std::unique_ptr<base::UnixSocket> producer_socket_;
  std::string relay_socket_name_;

  // The number of preallocated relay connections. The relay service will keep
  // established connections to the host to reduce connection delay on new
  // incoming connections from local producers.
  // The following relationships should hold true:
  //
  // 1. No incoming connections:
  //   prealloc_conns_.size() + connecting_relay_conns.size() == kPreallocConns.
  // 2. On incmoing new connection:
  //   If prealloc_conns_.empty():
  //     pending_socket_pairs_.size() + kPreallocConns ==
  //     connecting_relay_conns_.size().
  //   Else:
  //     prealloc_conns_.size() <= kPreallocConns.
  //
  constexpr static size_t kPreallocConns = 1;
  // Keeps the established relay connections.
  std::vector<base::UnixSocketRaw> prealloc_conns_;
  // keepts the relay connections being connected.
  std::vector<std::unique_ptr<base::UnixSocket>> connecting_relay_conns_;
  // Keeps the socket pairs while waiting for relay connections to be
  // established.
  std::vector<std::unique_ptr<SocketPair>> pending_socket_pairs_;

  SocketRelayHandler socket_relay_handler_;
};

}  // namespace perfetto

#endif  // SRC_TRACED_RELAY_RELAY_SERVICE_H_
