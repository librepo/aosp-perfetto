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

#include <functional>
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
      const std::string& producer_name,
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

  // See TracingSessionArgs.stop_complete_callback to get a notification when
  // the tracing session is fully stopped and all data source have acked.
  virtual void Stop() = 0;

  // Struct passed as argument to the callback passed to ReadTrace().
  // [data, size] is guaranteed to contain 1 or more full trace packets, which
  // can be decoded using trace.proto. No partial or truncated packets are
  // exposed.
  struct ReadTraceCallbackArgs {
    const char* data{};
    size_t size{};

    // When false, this will be the last invocation of the callback for this
    // read cycle.
    bool has_more{};
  };

  // Reads back the trace data. Can be called at any point during the trace.
  // Typically, but not neecessarily, after the stop. Reading the trace data
  // is a destructive operation (w.r.t. content of the trace buffer) and is not
  // idempotent. A single ReadTrace() call can yield >1 callbacks invocations.
  using ReadTraceCallback = std::function<void(ReadTraceCallbackArgs)>;
  virtual void ReadTrace(ReadTraceCallback) = 0;
};

struct TracingSessionArgs {
  const TraceConfig* trace_config = nullptr;

  // If not empty this callback will be invoked when tracing is disabled.
  // Thid can happen either when explicitly calling TracingSession.Stop() or
  // when the trace reaches its |duration_ms| time limit.
  // This callback will be invoked on an internal perfetto thread.
  std::function<void()> stop_complete_callback{};

  // If not set, starts the session on the first available backend.
  BackendType backend_type{};
};

class Tracing {
 public:
  // Initializes Perfetto with the given backends in the calling process and/or
  // with a user-provided backend. Can only be called once.
  static void Initialize(const TracingInitArgs&);

  // For producer methods to injecet data into the trace see data_source.h.

  // For the moment this can be used only when initializing tracing in
  // kInProcess mode. For the system mode use the 'bin/perfetto' cmdline client.
  static std::unique_ptr<TracingSession> CreateSession(
      const TracingSessionArgs&);

 private:
  Tracing() = delete;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_TRACING_H_
