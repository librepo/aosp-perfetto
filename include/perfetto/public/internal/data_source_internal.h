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
#include "perfetto/public/trace_writer_base.h"

namespace perfetto {

class DataSourceBase;
class TraceWriterBase;

namespace internal {

// There is one of these object per DataSource instance (up to
// kMaxDataSourceInstances).
struct DataSourceState {
  BufferId buffer_id = 0;
  TracingBackendId backend_id = 0;
  uint64_t data_source_instance_id = 0;

  // Lock is used to prevent that the client code tries to access its own
  // DataSource instance on its own thread(s) from DataSource::Trace() while
  // the internal IPC thread destroys that because of StopDataSource().
  // This lock is not held to implement Trace() and its used only if the trace
  // code wants to access its own data source state.
  std::mutex lock;
  std::unique_ptr<DataSourceBase> data_source;
};

// This is to allow placement new on demand and avoid static initializers and
// exit destructors.
struct DataSourceStateStorage {
  alignas(DataSourceState) char storage[sizeof(DataSourceState)];
};

struct DataSourceStaticState {
  uint32_t id;  // Unique ID, assigned at registration time.
  std::atomic<uint32_t> valid_instances;
  std::array<DataSourceStateStorage, kMaxDataSourceInstances> instances;

  inline DataSourceState* TryGet(size_t index) {
    return valid_instances & (1 << index)
               ? reinterpret_cast<DataSourceState*>(&instances[index])
               : nullptr;
  }

  inline void CompilerAsserts() {
    static_assert(sizeof(valid_instances) * 8 >= kMaxDataSourceInstances,
                  "kMaxDataSourceInstances too high");
  }
};

// Per-DataSource-type thread-local state.
struct DataSourceThreadLocalState {
  // One entry per instances.
  std::array<std::unique_ptr<TraceWriterBase>, kMaxDataSourceInstances>
      trace_writers{};
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_DATA_SOURCE_INTERNAL_H_
