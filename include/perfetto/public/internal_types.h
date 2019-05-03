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

#ifndef INCLUDE_PERFETTO_PUBLIC_INTERNAL_TYPES_H_
#define INCLUDE_PERFETTO_PUBLIC_INTERNAL_TYPES_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

// Internal implementation details that must be exposed to the public API
// to implement inline functions. Embedders should not depend on this, this is
// not guaranteed to be a stable API.

// No perfetto headers (other than /public/ and protozero) should be here.
#include "perfetto/public/trace_writer_base.h"

#define PERFETTO_INTERNAL_UNLIKELY(_x) __builtin_expect(!!(_x), 0)

namespace perfetto {

class DataSourceBase;

namespace internal {

using BufferId = uint16_t;  // TODO static_assert that it doesn't diverge.

// Max concurrent tracing sessions.
constexpr size_t kMaxSessions = 8;

// Max numbers of data sources that can be registered in a process.
constexpr size_t kMaxDataSources = 32;

// There is one of these object per DataSource type per concurrent session.
struct Session {
  bool initialized;
  BufferId buffer_id;
  uint64_t data_source_instance_id;

  // Lock is used (Well it's not really fully used in this CL) to prevent that
  // the client code tries to access its own DataSource instance while the
  // internal IPC thread destroys that (because of StopDataSource()).
  std::mutex lock;
  std::unique_ptr<DataSourceBase> data_source;
};

// This is to allow placement new on demand and avoid static initializers and
// exit destructors.
struct SessionStorage {
  alignas(Session) char storage[sizeof(Session)];
};

struct DataSourceStaticState {
  uint32_t id;  // Unique ID, assigned at registration time.
  std::atomic<uint32_t> enabled_sessions;
  std::array<SessionStorage, kMaxSessions> sessions;

  // Unsafe, can be used only after the i-th slot has been placement-new-ed.
  inline Session* session(size_t i) {
    return reinterpret_cast<Session*>(&sessions[i]);
  }

  inline void CompilerAsserts() {
    static_assert(sizeof(enabled_sessions) * 8 >= kMaxSessions,
                  "kMasSessions too high");
  }
};

// Organization of the thread-local storage
// ----------------------------------------
// First of all, remember the cardinality of the problem: at any point in time
// there are M data sources registered and up to N concurrent tracing sessions
// (so up to M * N data source instances around). Each data source instance can
// be accessed by up to T threads (T is not really bound).
// We can safely put hard limits both to M and N (i.e. say that we support at
// most 32 data source types per process and up to 8 concurrent sessions).
//
// We want to make it so from the Context viewpoint there is only one global
// TLS object, regardless of M and N. This allow to deal with at-thread-exit
// destruction only in one place (instead of N, M or M*N).
//
// Visually:
//                     [    Thread 1   ] [    Thread 2   ]    [    Thread T   ]
//                     +---------------+ +---------------+    +---------------+
// Data source Foo     |               | |               |    |               |
//  Tracing session 1  |     TLS       | |     TLS       |    |     TLS       |
//  Tracing session 2  |    Object     | |    Object     |    |    Object     |
//  Tracing session 3  |               | |               |    |               |
//                     |               | |               |    |               |
// Data source Bar     |               | |               |    |               |
//  Tracing session 1  |               | |               |    |               |
//  Tracing session 2  |               | |               |    |               |
//                     +---------------+ +---------------+    +---------------+

// So, each TLS Object is organized as an array of M DataSourceThreadLocalState.
// Each DSTLS itself is an array of up to N per-sessions object.
// The only per-session object for now is the TraceWriter.
// So for each data source, for each session, for each thread we keep one
// TraceWriter.
// The lookup is O(1). Given the TLS object,  the TraceWriter is just tls[M][N].
struct DataSourceThreadLocalState {
  ~DataSourceThreadLocalState() { destroyed = true; }

  bool destroyed = false;
  std::array<std::unique_ptr<TraceWriterBase>, kMaxSessions> trace_writers{};
};

using FactoryMethod = std::function<std::unique_ptr<DataSourceBase>()>;

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_TYPES_H_
