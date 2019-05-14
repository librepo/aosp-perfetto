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

// This object maintains the internal state of a data source that is used only
// to implement the tracing mechanics and is not exposed to the API client.
// There is one of these object per DataSource instance (up to
// kMaxDataSourceInstances).
struct DataSourceState {
  // The central buffer id that all TraceWriter(s) created by this data source
  // must target.
  BufferId buffer_id = 0;

  // The index within TracingMuxerImpl.backends_. Practically it allows to
  // lookup the Producer object, and hence the IPC channel, for this data
  // source.
  TracingBackendId backend_id = 0;

  // The instance id as assigned by the tracing service. Note that because a
  // process can be connected to >1 services, this ID is not globally unique but
  // is only unique within the scoped of its backend.
  // Only the tuple (backend_id, data_source_instance_id) is globally unique.
  uint64_t data_source_instance_id = 0;

  // This lock is not held to implement Trace() and its used only if the trace
  // code wants to access its own data source state.
  // This is to prevent that accessing the data source on an arbitrary embedder
  // thread races with the internal IPC thread destroying the data source
  // because of a end-of-tracing notification form the service.
  std::mutex lock;
  std::unique_ptr<DataSourceBase> data_source;
};

// This is to allow placement new on demand and avoid static initializers and
// exit destructors.
struct DataSourceStateStorage {
  alignas(DataSourceState) char storage[sizeof(DataSourceState)];
};

// Per-DataSource-type global state.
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
