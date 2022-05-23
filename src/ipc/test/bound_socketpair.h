/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_IPC_TEST_BOUND_SOCKETPAIR_H_
#define SRC_IPC_TEST_BOUND_SOCKETPAIR_H_

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/unix_socket.h"

// Implements a simple process-global binding scope for a client/server
// socket connection. Only one connection is allowed at a time, so no
// address information is needed.
// Tests should call InitializeBoundSocketPair() at test startup time.
// Afterwards, the client and server portions can take the handles
// GetBoundSocketPair().client_socket and ().server_socket for communication.
namespace perfetto {
namespace ipc {

struct BoundSocketPair {
  base::ScopedSocketHandle client_socket;
  base::ScopedSocketHandle server_socket;
};

// Returns a pair of ScopedSocketHandles backed by Zircon kernel sockets.
BoundSocketPair& GetBoundSocketPair();

// Initializes GetCurrentBoundSocketPair() with a newly connected pair.
void InitializeBoundSocketPair(base::SockFamily sock_family);

}  // namespace ipc
}  // namespace perfetto

#endif  // SRC_IPC_TEST_BOUND_SOCKETPAIR_H_
