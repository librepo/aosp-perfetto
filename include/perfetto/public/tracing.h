/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_PUBLIC_TRACING_H_
#define INCLUDE_PERFETTO_PUBLIC_TRACING_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>

namespace perfetto {

namespace base {
class TaskRunner;
}

class TracingBackend;  // Declared below.
class ProducerEndpoint;
class ConsumerEndpoint;
class Platform;
class Producer;

struct TracingInitArgs {
  enum Backends : uint32_t {
    // Connects to a previously-initialized perfetto tracing backend for
    // in-process. If the in-process backend has not been previously initialized
    // it will do so and spawn the tracing service.
    kInProcess = 1 << 0,

    // Connects to the system tracing service using a UNIX socket.
    kSystem = 1 << 1,

    // Used to provide a custom IPC transport to connect to the service.
    // |custom_backend| must be non-null and point to an indefinitely lived
    // instance.
    kCustom = 1 << 2,

    // Similar to the kInProcess case but spawns the service in a dedicated
    // process. Only processes within the same app can connect to it (the
    // app needs to take care passing the socket fds over to other processes).
    // External processes cannot connect to that.
    // This is a way to isolate the app from the service performance-wise and
    // stability-wise.
    // TODO: implement this.
    // kOutOfProcessPrivateBackend = 1 << 3,
  };
  uint32_t backends = 0;         // One or more Backends.
  Platform* platform = nullptr;  // [Required] Platform implementation.
  TracingBackend* custom_backend = nullptr;  // [Optional].
};

// The embedder can (but doesn't have to) extend this to provide a custom
// way to reach the service. This is for peculiar cases (mostly chromium) where
// the embedder wants to override the IPC transport (e.g. use Mojo).
class TracingBackend {
 public:
  virtual ~TracingBackend();

  // The same lifetime guarantees of core/tracing_service.h apply.
  virtual std::unique_ptr<ProducerEndpoint> ConnectProducer(
      Producer*,
      ::perfetto::base::TaskRunner*) = 0;
};

class Tracing {
 public:
  // Initializes Perfetto with the given backends in the calling process and/or
  // with a user-provided backend. Can only be called once.
  static void Initialize(const TracingInitArgs&);

 private:
  Tracing() = delete;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_TRACING_H_
