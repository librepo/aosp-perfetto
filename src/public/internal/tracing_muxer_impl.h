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

#ifndef SRC_PUBLIC_INTERNAL_TRACING_MUXER_IMPL_H_
#define SRC_PUBLIC_INTERNAL_TRACING_MUXER_IMPL_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <bitset>
#include <memory>
#include <vector>

#include "perfetto/base/thread_checker.h"
#include "perfetto/base/thread_task_runner.h"
#include "perfetto/public/internal/basic_types.h"
#include "perfetto/public/internal/tracing_muxer.h"
#include "perfetto/tracing/core/basic_types.h"
#include "perfetto/tracing/core/data_source_descriptor.h"

namespace perfetto {

class DataSourceBase;
class TraceWriterBase;
struct TracingInitArgs;
class TracingBackend;
class ProducerEndpoint;
class DataSourceConfig;

namespace internal {

struct DataSourceStaticState;

// This class acts as a bridge between the public API and the TracingBackend(s).
// It exposes a simplified view of the world to the API methods handling all the
// bookkeeping to map data source instances and trace writers to the various
// backends.
class TracingMuxerImpl : public TracingMuxer {
 public:
  static void InitializeInstance(const TracingInitArgs&);

  explicit TracingMuxerImpl(const TracingInitArgs&);

  // TracingMuxer implementation.
  bool RegisterDataSource(const DataSourceDescriptor&,
                          DataSourceFactory,
                          DataSourceStaticState*) override;
  std::unique_ptr<TraceWriterBase> CreateTraceWriter(DataSourceState*) override;

  void UpdateDataSourcesOnAllBackends();
  void OnProducerConnected(TracingBackendId);
  void OnProducerDisconnected(TracingBackendId);
  void OnDataSourceStartRequest(TracingBackendId,
                                DataSourceInstanceID,
                                const DataSourceConfig&);
  void OnDataSourceStopRequest(DataSourceInstanceID);

 private:
  class ProducerImpl;

  struct RegisteredDataSource {
    DataSourceDescriptor descriptor;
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
  RegisteredBackend* GetBackend(TracingBackendId id);

  base::ThreadTaskRunner thread_task_runner_;
  std::vector<RegisteredDataSource> registered_data_sources_;
  std::vector<RegisteredBackend> backends_;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

}  // namespace internal
}  // namespace perfetto

#endif  // SRC_PUBLIC_INTERNAL_TRACING_MUXER_IMPL_H_
