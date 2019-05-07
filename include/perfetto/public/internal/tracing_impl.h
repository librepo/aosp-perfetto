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

#ifndef INCLUDE_PERFETTO_PUBLIC_INTERNAL_TRACING_IMPL_H_
#define INCLUDE_PERFETTO_PUBLIC_INTERNAL_TRACING_IMPL_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <bitset>
#include <memory>
#include <vector>

#include "perfetto/public/internal/basic_types.h"
#include "perfetto/public/internal/tracing_tls.h"
#include "perfetto/public/platform.h"

// TODO use PIMPL pattern.

namespace perfetto {

class DataSourceBase;
class TraceWriterBase;
struct TracingInitArgs;
class TracingBackend;
class ProducerEndpoint;
class DataSourceConfig;
class DataSourceDescriptor;

namespace internal {

struct DataSourceStaticState;

// This class acts as a bridge between the public API and the TracingBackend(s).
// It exposes a simplified view of the world to the API methods handling all the
// bookkeeping to map data source instances and trace writers to the various
// backends.
class TracingImpl {
 public:
  inline static TracingImpl* Get() { return instance_; }
  static void Initialize(const TracingInitArgs&);

  explicit TracingImpl(const TracingInitArgs&);

  inline TracingTLS* GetOrCreateTLS() {
    return static_cast<TracingTLS*>(platform_->GetOrCreateTheadLocalObject());
  }

  using DataSourceFactory = std::function<std::unique_ptr<DataSourceBase>()>;
  bool RegisterDataSource(const DataSourceDescriptor&,
                          DataSourceFactory,
                          DataSourceStaticState*);

  // It identifies the right backend and forwards the call to it.
  std::unique_ptr<TraceWriterBase> CreateTraceWriter(DataSourceState*);

 private:
  class ProducerImpl;
  friend class ProducerImpl;

  struct RegisteredDataSource {
    // The unique_ptr here is because we cannot pull
    // core/data_source_descriptor.h from this header file.
    std::unique_ptr<DataSourceDescriptor> descriptor;

    DataSourceFactory factory;
    DataSourceStaticState* static_state;
  };

  struct RegisteredBackend {
    std::unique_ptr<TracingBackend> backend;
    std::unique_ptr<ProducerImpl> producer;

    // Set of data sources that have been actually registered on the backend.
    // This can be a subset of the global |registered_data_sources_| if
    // data sources register before the backend is fully connected.
    std::bitset<kMaxDataSources> registered_data_sources;
    bool connected = false;
  };

  void UpdateDataSourcesOnAllBackends();
  void OnProducerConnected(ProducerImpl*);
  void OnProducerDisconnected(ProducerImpl*);
  void OnDataSourceStartRequest(ProducerImpl*,
                                uint64_t,
                                const DataSourceConfig&);
  void OnDataSourceStopRequest(ProducerImpl*, uint64_t);
  RegisteredBackend* GetBackend(TracingBackendId id);

  static TracingImpl* instance_;

  Platform* platform_ = nullptr;
  std::vector<RegisteredDataSource> registered_data_sources_;
  std::vector<RegisteredBackend> backends_;
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_INTERNAL_TRACING_IMPL_H_
