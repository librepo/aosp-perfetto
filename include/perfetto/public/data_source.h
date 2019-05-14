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

// Base class with the virtual methods to get start/stop notifications.
// Embedders are supposed to derive the templated version below, not this one.
class DataSourceBase {
 public:
  virtual ~DataSourceBase();

  // On setup is invoked when tracing is configured. In most cases this happens
  // just before starting the trace. In the case of deferred started (see
  // deferred_start in trace_config.proto) start might happen later.
  struct SetupArgs {
    const DataSourceConfig* config;
  };
  virtual void OnSetup(SetupArgs);

  struct StartArgs {};
  virtual void OnStart(StartArgs);

  struct StopArgs {};
  virtual void OnStop(StopArgs);
};

// Templated base class meant to be derived by embedders to create a custom data
// source.
template <typename T>
class DataSource : public DataSourceBase {
 public:
  // This is used only for GetDataSourceLocked(), in the (rare) case where the
  // tracing code wants to access the state of its data source from the Trace()
  // method.
  class LockedHandle {
   public:
    LockedHandle(std::mutex* mutex, T* data_source)
        : lock_(*mutex), data_source_(data_source) {}
    LockedHandle(LockedHandle&&) = default;
    LockedHandle& operator=(LockedHandle&&) = default;
    T* operator->() { return data_source_; }
    T& operator*() { return *data_source_; }

   private:
    std::unique_lock<std::mutex> lock_;
    T* data_source_;
  };

  // Argument passed to the lambda function passed to Trace() (below).
  class TraceArgs {
   public:
    using TracePacketHandle =
        ::protozero::MessageHandle<::perfetto::protos::pbzero::TracePacket>;

    TraceArgs(TraceWriterBase* trace_writer, uint32_t instance_index)
        : trace_writer_(trace_writer), instance_index_(instance_index) {}

    TraceArgs(TraceArgs&&) noexcept = default;
    ~TraceArgs() = default;

    inline TracePacketHandle NewTracePacket() noexcept {
      return trace_writer_->NewTracePacket();
    }

    LockedHandle GetDataSourceLocked() {
      auto* internal_state = static_state_.TryGet(instance_index_);
      return LockedHandle(&internal_state->lock,
                          static_cast<T*>(internal_state->data_source.get()));
    }

   private:
    TraceArgs(const TraceArgs&) = delete;
    TraceArgs& operator=(const TraceArgs&) = delete;
    TraceWriterBase* const trace_writer_;
    uint32_t const instance_index_;
  };

  // The main tracing method. Tracing code should call this passiong a TraceFn
  // lambda as argument, with the folling signature: void(TraceArgs).
  // The lambda will be called only if tracing is enabled and the data source
  // has been enabled in the tracing config.
  // The lambda can be called more than once per Trace() call, in the case of
  // concurrent tracing sessions (or even if it's instantiated twice within
  // the same trace config).
  template <typename Lambda>
  static void Trace(Lambda tracing_fn) {
    constexpr auto kMaxDataSourceInstances = internal::kMaxDataSourceInstances;

    // |instances| is a per-class bitmap that tells:
    // 1. If the data source is enabled at all.
    // 2. Which sessions it's part of (in case of concurrent tracing instances).
    auto instances =
        static_state_.valid_instances.load(std::memory_order_relaxed);

    // This is the tracing fast-path. Bail out immediately if tracing is not
    // enabled (or tracing is enabled but not for this data source).
    if (PERFETTO_LIKELY(!instances))
      return;

    // See tracing_muxer.h for the structure of the TLS.
    // TODO(primiano): all the stuff below should be outlined. Or at least
    // we should have some compile-time traits like kOptimizeBinarySize /
    // kOptimizeTracingLatency.
    auto* tracing_impl = internal::TracingMuxer::Get();
    if (PERFETTO_UNLIKELY(!tls_state_)) {
      tls_state_ =
          &tracing_impl->GetOrCreateTLS()->data_sources_tls[static_state_.id];
    }

    for (uint32_t i = 0; i < kMaxDataSourceInstances; i++) {
      auto* internal_state = static_state_.TryGet(i);
      if (!internal_state)
        continue;

      auto& tls_writers = tls_state_->trace_writers;
      TraceWriterBase* trace_writer = tls_writers[i].get();

      if (PERFETTO_UNLIKELY(!trace_writer)) {
        tls_writers[i] = tracing_impl->CreateTraceWriter(internal_state);
        trace_writer = tls_writers[i].get();
        // Even in the case of out-of-IDs, SharedMemoryArbiterImpl returns a
        // NullTraceWriter. The returned pointer should never be nullptr.
        assert(trace_writer);
      }

      tracing_fn(TraceArgs(trace_writer, i));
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

  // This TLS object is a cached raw pointer and has delibrately no destructor.
  // The Platform implementation is supposed to create and manage the lifetime
  // of the Platform::ThreadLocalObject and take care of destroying it.
  static thread_local internal::DataSourceThreadLocalState* tls_state_;
};

}  // namespace perfetto

// The API client must use this in a translation unit. This is because it needs
// to instantiate the static storage for the datasource to allow the fastpath
// enabled check.
#define DEFINE_DATA_SOURCE_STATIC_MEMBERS(T)                   \
  template <>                                                  \
  perfetto::internal::DataSourceStaticState                    \
      perfetto::DataSource<T>::static_state_{};                \
  template <>                                                  \
  thread_local perfetto::internal::DataSourceThreadLocalState* \
      perfetto::DataSource<T>::tls_state_ = nullptr

#endif  // INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_
