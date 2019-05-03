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
#include "perfetto/public/internal_types.h"
#include "perfetto/public/trace_writer_base.h"
#include "perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

class ProducerEndpoint;
class Producer;
class DataSourceDescriptor;
class DataSourceBase;

// TODO: how is this going to work in component builds? We need to make sure
// that Context::Get() is XXX_EXPORT.

// This is a singleton object that is used to wire up producer and service
// within a process context. This is meant to solve the problem of multiple
// modules / libraries (e.g. chrome and v8, chrome and android's traced, node
// and v8) both using perfetto.
// This object abstracts away the IPC transport and provides a simpler API to
// build on top.
// TODO: find a better name. Should this be ProducerAPI? Tracing?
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

  // --------------------------
  // Layer 1: Data Source Layer
  // This should be used by most embedders that want to emit custom protos,
  // e.g., GPU data sources.
  // --------------------------

  // TODO can we avoid exposing the DSD type? Can it be proto bytes?
  // This requires the embedder to depend on perfetto/tracing/core which is bad.
  template <typename DataSourceType>
  void RegisterDataSource(const DataSourceDescriptor& dsd) {
    auto factory = [] {
      return std::unique_ptr<DataSourceBase>(new DataSourceType());
    };
    RegisterDataSourceInternal(dsd, factory, &DataSourceType::static_state_);
  }

  // TODO TrackEvent layer.

  // ---------------------------------------------
  // Internal stuff required to implement the rest
  // ---------------------------------------------
  // TODO: not sure about the API layering here. If we say that embedders can
  // provide a custom context, than they need to know about the "internal"
  // namespace details. Maybe it's fine? Or Maybe there is a way to avoid
  // exposing them. Have to think more.
  virtual internal::DataSourceThreadLocalState* GetDataSourceTLS(
      uint32_t data_source_id) = 0;

  virtual std::unique_ptr<TraceWriterBase> CreateTraceWriter(
      internal::BufferId) = 0;

  virtual void RegisterDataSourceInternal(const DataSourceDescriptor&,
                                          internal::DataSourceFactory,
                                          internal::DataSourceStaticState*) = 0;

 protected:
  Context();
  virtual ~Context();
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_PUBLIC_CONTEXT_H_
