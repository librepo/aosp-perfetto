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

// No perfetto headers (other than public) should be leaked here.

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

struct Session {
  bool initialized;
  std::mutex lock;
  BufferId buffer_id;
  uint64_t data_source_instance_id;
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

  // Unsafe, can be used only after has been placement-new-ed.
  inline Session* session(size_t i) {
    return reinterpret_cast<Session*>(&sessions[i]);
  }

  void CompilerAssert() {
    static_assert(sizeof(enabled_sessions) * 8 >= kMaxSessions,
                  "kMasSessions too high");
  }
};

struct DataSourceThreadLocalState {
  ~DataSourceThreadLocalState() { destroyed = true; }

  bool destroyed = false;
  std::array<std::unique_ptr<TraceWriterBase>, kMaxSessions> trace_writers{};
};

using FactoryMethod = std::function<std::unique_ptr<DataSourceBase>()>;

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_TYPES_H_
