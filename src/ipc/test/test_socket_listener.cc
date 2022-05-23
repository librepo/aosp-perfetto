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

#ifndef SRC_IPC_TEST_TEST_SOCKET_LISTENER_H_
#define SRC_IPC_TEST_TEST_SOCKET_LISTENER_H_

#include "src/ipc/test/test_socket_listener.h"

namespace perfetto {
namespace ipc {

FakeSingleSocketListener::FakeSingleSocketListener(
    base::ScopedSocketHandle pending_socket,
    base::SockFamily socket_family,
    base::TaskRunner* task_runner)
    : pending_socket_(std::move(pending_socket)),
      socket_family_(socket_family),
      task_runner_(task_runner) {
  PERFETTO_DCHECK(pending_socket_);
  PERFETTO_DCHECK(task_runner_);
}

FakeSingleSocketListener::~FakeSingleSocketListener() {
  PERFETTO_DCHECK(stopped_);
}

bool FakeSingleSocketListener::StartListening(
    std::function<void(base::ScopedSocketHandle, base::SockFamily)>
        on_connect) {
  PERFETTO_DCHECK(pending_socket_);
  task_runner_->PostTask([this, on_connect]() {
    on_connect(std::move(pending_socket_), socket_family_);
    pending_socket_.reset();
  });
  return true;
}

void FakeSingleSocketListener::StopListening() {
  PERFETTO_DCHECK(!pending_socket_);
  PERFETTO_DCHECK(!stopped_);
  stopped_ = true;
}

}  // namespace ipc
}  // namespace perfetto

#endif  // SRC_IPC_TEST_TEST_SOCKET_LISTENER_H_
