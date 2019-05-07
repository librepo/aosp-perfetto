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

#ifndef INCLUDE_PERFETTO_PUBLIC_INTERNAL_DATA_SOURCE_INTERNAL_H_
#define INCLUDE_PERFETTO_PUBLIC_INTERNAL_DATA_SOURCE_INTERNAL_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

// No perfetto headers (other than /public/ and protozero) should be here.
#include "perfetto/public/internal/basic_types.h"

namespace perfetto {

class DataSourceBase;
class TraceWriterBase;

namespace internal {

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

// Per-DataSource-type thread-local state.
struct DataSourceThreadLocalState {
  // One entry per tracing session.
  std::array<std::unique_ptr<TraceWriterBase>, kMaxSessions> trace_writers{};
};

// TODO: is this used?
using DataSourceFactory = std::function<std::unique_ptr<DataSourceBase>()>;

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_DATA_SOURCE_INTERNAL_H_
