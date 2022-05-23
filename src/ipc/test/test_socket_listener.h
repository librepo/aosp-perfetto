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

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/ipc/host.h"

namespace perfetto {
namespace ipc {

// A test-only implementation of AbstractSocketListener which supplies
// an enqueued socket handle to the listener when StartListening() is called.
class FakeSingleSocketListener : public Host::AbstractSocketListener {
 public:
  FakeSingleSocketListener(base::ScopedSocketHandle pending_socket,
                           base::SockFamily socket_family,
                           base::TaskRunner* task_runner);
  ~FakeSingleSocketListener() override;

  FakeSingleSocketListener(const FakeSingleSocketListener& other) = delete;
  void operator=(const FakeSingleSocketListener& other) = delete;

  // host::AbstractSocketListener implementation.
  bool StartListening(
      std::function<void(base::ScopedSocketHandle, base::SockFamily)>
          on_connect) override;
  void StopListening() override;

 private:
  base::ScopedSocketHandle pending_socket_;
  base::SockFamily socket_family_;
  base::TaskRunner* task_runner_;
  bool stopped_ = false;
};

}  // namespace ipc
}  // namespace perfetto
