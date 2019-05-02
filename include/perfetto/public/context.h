/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_PUBLIC_CONTEXT_H_
#define INCLUDE_PERFETTO_PUBLIC_CONTEXT_H_

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

// No perfetto headers should be leaked here.
// Only protozero is allowed.

#include "perfetto/protozero/message.h"
#include "perfetto/protozero/message_handle.h"
#include "perfetto/public/internal.h"
#include "perfetto/public/trace_writer_base.h"
#include "perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

// TODO unnest the class from TracingService so it can be forward declared.
class ProducerEndpoint;
class Producer;
class DataSourceDescriptor;
class DataSourceConfig;
class DataSourceBase;

// TODO: find a better name.
class Context {
 public:
  struct InitArgs {
    enum class Mode { kInProcess = 0, kSystem };
    Mode mode = Mode::kInProcess;
  };

  static void Initialize(const InitArgs&);

  // Returns the global context for the current process.
  // Context::Initialize() must have been called or this will crash.
  static Context* Get();

  // -------------------------
  // Layer 0: Raw Producer API
  // -------------------------
  virtual ProducerEndpoint* GetProducerEndpoint() = 0;
  virtual Producer* GetProducer() = 0;

  // --------------------------
  // Layer 1: Data Source Layer
  // --------------------------
  template <typename DataSourceType>
  void RegisterDataSource(const DataSourceDescriptor& dsd) {
    auto factory = [] {
      return std::unique_ptr<DataSourceBase>(new DataSourceType());
    };
    RegisterDataSourceInternal(dsd, factory, &DataSourceType::static_state_);
  }

  // ---------------------------------------------
  // Internal stuff required to implement the rest
  // ---------------------------------------------
  virtual internal::DataSourceThreadLocalState* GetDataSourceTLS(
      uint32_t data_source_id) = 0;

  virtual std::unique_ptr<TraceWriterBase> CreateThreadLocalTraceWriter(
      internal::BufferId) = 0;

  virtual void RegisterDataSourceInternal(const DataSourceDescriptor&,
                                          internal::FactoryMethod,
                                          internal::DataSourceStaticState*) = 0;

 protected:
  Context();
  virtual ~Context();
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_CONTEXT_H_
