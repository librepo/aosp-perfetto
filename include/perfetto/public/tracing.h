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

// The only header that embedders should include to get everything.

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>

#include "perfetto/public/data_source.h"
#include "perfetto/public/platform.h"

namespace perfetto {

namespace base {
class TaskRunner;
}

class TracingBackend;  // Declared below.
class ProducerEndpoint;
class ConsumerEndpoint;
class Platform;
class Consumer;
class Producer;
class TraceConfig;

enum BackendType : uint32_t {
  kUnspecified = 0,

  // Connects to a previously-initialized perfetto tracing backend for
  // in-process. If the in-process backend has not been previously initialized
  // it will do so and spawn the tracing service.
  kInProcessBackend = 1 << 0,

  // Connects to the system tracing service using a UNIX socket.
  kSystemBackend = 1 << 1,

  // Used to provide a custom IPC transport to connect to the service.
  // |custom_backend| must be non-null and point to an indefinitely lived
  // instance.
  kCustomBackend = 1 << 2,

  // Similar to the kInProcess case but spawns the service in a dedicated
  // process. Only processes within the same app can connect to it (the
  // app needs to take care passing the socket fds over to other processes).
  // External processes cannot connect to that.
  // This is a way to isolate the app from the service performance-wise and
  // stability-wise.
  // TODO: implement this.
  // kOutOfProcessPrivateBackend = 1 << 3,
};

struct TracingInitArgs {
  uint32_t backends = 0;         // One or more BackendFlags.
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

  virtual std::unique_ptr<ConsumerEndpoint> ConnectConsumer(
      Consumer*,
      ::perfetto::base::TaskRunner*) = 0;
};

class TracingSession {
 public:
  virtual ~TracingSession();

  // TODO: like in DataSourceConfig case, this requires the caller to include
  // a header outside of public. Move TraceConfig into /public/.
  virtual void Start() = 0;
  virtual void Stop() = 0;

  // TODO: add a method to read back the trace data.
  // virtual ReadTrace() = 0.
};

struct TracingSessionArgs {
  const TraceConfig* trace_config = nullptr;

  // TODO(primiano): add std::string output_trace_file_path for directly writing
  // the trace into FDs without readback roundtrips. It's already supported by
  // the service.

  // If not set, starts the session on the first available backend.
  BackendType backend_type{};
};

class Tracing {
 public:
  // Initializes Perfetto with the given backends in the calling process and/or
  // with a user-provided backend. Can only be called once.
  static void Initialize(const TracingInitArgs&);

  // Producer: see data_source.h

  // Consumer methods.

  // For the moment this can be used only when initializing tracing in
  // kInProcess mode. For the system mode use the 'perfetto' cmdline client.
  static std::unique_ptr<TracingSession> CreateSession(
      const TracingSessionArgs&);

 private:
  Tracing() = delete;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_TRACING_H_
