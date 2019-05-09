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

#ifndef INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_
#define INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_

// This header contains the key class (DataSource) that a producer app should
// override in order to create a custom data source that gets tracing Start/Stop
// notifications and emits tracing data.

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>

#include "perfetto/protozero/message.h"
#include "perfetto/protozero/message_handle.h"
#include "perfetto/public/compiler.h"
#include "perfetto/public/internal/basic_types.h"
#include "perfetto/public/internal/data_source_internal.h"
#include "perfetto/public/internal/tracing_muxer.h"
#include "perfetto/public/trace_writer_base.h"
#include "perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

class DataSourceConfig;

class DataSourceBase {
 public:
  virtual ~DataSourceBase();

  // TODO: introduce SetupArgs, StartArgs, StopArgs, even if they are empty
  // structs. It's more future proof in terms of API compat.
  struct SetupArgs {
    const DataSourceConfig* config;
  };
  virtual void OnSetup(SetupArgs) = 0;

  struct StartArgs {};
  virtual void OnStart(StartArgs) = 0;

  struct StopArgs {};
  virtual void OnStop(StopArgs) = 0;
};

template <typename T>
class DataSource : public DataSourceBase {
 public:
  // Argument passed to the lambda argument of Trace() (below).
  template <typename PacketType>
  struct TraceArgs {
    PacketType* packet;

    // TODO: add a getter for the DataSource instance, handling the scoped lock.
    // Something like:
    // LockedHandle<T> data_source();
    // which under the hoods holds instance.lock;
  };

  template <typename PacketType, typename LambdaType>
  static void Trace(LambdaType tracing_fn) {
    constexpr auto kMaxDataSourceInstances = internal::kMaxDataSourceInstances;

    // |instances| is a per-class bitmap that tells:
    // 1. If the data source is enabled at all.
    // 2. Which sessions it's part of (in case of concurrent tracing instances).
    auto instances =
        static_state_.valid_instances.load(std::memory_order_relaxed);
    if (PERFETTO_LIKELY(!instances))
      return;

    // See tracing_muxer.h for the structure of the TLS.
    // TODO: binary size: all the stuff below should be outlined. Or at least
    // we should have some compile-time traits like kOptimizeBinarySize /
    // kOptimizeTracingLatency.
    auto* tracing_impl = internal::TracingMuxer::Get();
    if (PERFETTO_UNLIKELY(!tls_state_)) {
      tls_state_ =
          &tracing_impl->GetOrCreateTLS()->data_sources_tls[static_state_.id];
    }

    // TODO: how do we prevent that another TLS destructor (that runs after
    // ours) resurrects our TLS after has been destoyed?

    for (uint32_t i = 0; i < kMaxDataSourceInstances; i++) {
      if (!(instances & (1 << i)))
        continue;

      auto& tls_writers = tls_state_->trace_writers;
      TraceWriterBase* trace_writer = tls_writers[i].get();

      if (PERFETTO_UNLIKELY(!trace_writer)) {
        auto* internal_state = static_state_.instance(i);
        tls_writers[i] = tracing_impl->CreateTraceWriter(internal_state);
        trace_writer = tls_writers[i].get();
        assert(trace_writer);  // TODO: fail with out-of-slots error here?
      }

      auto packet = trace_writer->NewTracePacket();
      tracing_fn(TraceArgs<PacketType>{&*packet});
    }
  }

  // Registers the data source on all tracing backends, including ones that
  // connect after the registration. Doing so enables the data source to receive
  // Setup/Start/Stop notifications and makes the Trace() method work when
  // tracing is enabled and the data source is selected.
  // This must be called after Tracing::Initialize().
  static void Register(const DataSourceDescriptor& descriptor) {
    auto factory = [] { return std::unique_ptr<DataSourceBase>(new T()); };
    auto* tracing_impl = internal::TracingMuxer::Get();
    tracing_impl->RegisterDataSource(descriptor, factory, &static_state_);
  }

  // Static state. Accessed by the static Trace() method fastpaths.
  static internal::DataSourceStaticState static_state_;

  // TODO: do some perf tests. I am not 100% sure that caching a pointer in a
  // per-data-source TLS is particularly faster than accessing the one global
  // Context's TLS, by doing tracing->GetOrCreateTLS()->data_sources_tls[id].
  // It's definitely not-slower but then I don't know if we can hit some TLS
  // slot limits if we use one slot per data source, instead than one slot in
  // total (the context one).

  // This TLS object is a cached raw pointer and has no destructor delibrately.
  // The Context is supposed to create and manage the lifetime of the actual
  // per-thread DataSourceThreadLocalState obtained via CreateTraceWriter().
  static thread_local internal::DataSourceThreadLocalState* tls_state_;
};

}  // namespace perfetto

#define DEFINE_DATA_SOURCE_STATIC_MEMBERS(T)                   \
  template <>                                                  \
  perfetto::internal::DataSourceStaticState                    \
      perfetto::DataSource<T>::static_state_{};                \
  template <>                                                  \
  thread_local perfetto::internal::DataSourceThreadLocalState* \
      perfetto::DataSource<T>::tls_state_ = nullptr

#endif  // INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_
