/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "perfetto/public/abi/data_source_abi.h"

#include <bitset>

#include "perfetto/tracing/data_source.h"
#include "protos/perfetto/common/data_source_descriptor.gen.h"
#include "src/shared_lib/stream_writer.h"

namespace {

class ShlibDataSource : public perfetto::DataSourceBase {
 public:
  explicit ShlibDataSource(std::atomic<bool>* enabled) : enabled_(enabled) {}

  void OnSetup(const SetupArgs& args) override {
    // XXX Call custom user callback
    std::lock_guard<std::mutex> lock(mu_);
    const bool was_enabled = enabled_instances_.any();
    enabled_instances_.set(args.internal_instance_index);
    if (!was_enabled && enabled_instances_.any()) {
      enabled_->store(true, std::memory_order_release);
    }
  }

  // Optional callbacks for tracking the lifecycle of the data source.
  void OnStart(const StartArgs&) override {
    // XXX Call custom user callback
  }

  void OnStop(const StopArgs& args) override {
    // XXX Call custom user callback

    std::lock_guard<std::mutex> lock(mu_);
    enabled_instances_.reset(args.internal_instance_index);
    if (enabled_instances_.none()) {
      enabled_->store(false, std::memory_order_release);
    }
  }

 private:
  std::atomic<bool>* enabled_;
  std::mutex mu_;
  // Guarded by mu_
  std::bitset<perfetto::internal::kMaxDataSourceInstances> enabled_instances_;
};

struct DataSourceTraits {
  static perfetto::internal::DataSourceThreadLocalState* GetDataSourceTLS(
      perfetto::internal::DataSourceStaticState* static_state,
      perfetto::internal::TracingTLS* root_tls) {
    auto* ds_tls = &root_tls->data_sources_tls[static_state->index];
    // The per-type TLS is either zero-initialized or must have been
    // initialized for this specific data source type.
    assert(!ds_tls->static_state ||
           ds_tls->static_state->index == static_state->index);
    return ds_tls;
  }
};

struct TracePointTraits {
  // By default, every call to DataSource::Trace() will record trace events
  // for every active instance of that data source. A single trace point can,
  // however, use a custom set of enable flags for more fine grained control
  // of when that trace point is active.
  //
  // DANGER: when doing this, the data source must use the appropriate memory
  // fences when changing the state of the bitmap.
  //
  // |TraceWithInstances| may be optionally given an additional parameter for
  // looking up the enable flags. That parameter is passed as |TracePointData|
  // to |GetActiveInstances|. This is, for example, used by TrackEvent to
  // implement per-category enabled states.
  using TracePointData = perfetto::internal::DataSourceTypeState*;
  static constexpr std::atomic<uint32_t>* GetActiveInstances(TracePointData s) {
    return s->ValidInstances();
  }
};

}  // namespace

PERFETTO_ATOMIC(bool) perfetto_atomic_false = ATOMIC_VAR_INIT(false);

struct perfetto_ds_type_impl* perfetto_ds_type_impl_create(
    PERFETTO_ATOMIC(PERFETTO_ATOMIC(bool) *) * enabled_ptr,
    const char* data_source_type_name) {
  // XXX other properties could be set by the caller.
  perfetto::DataSourceDescriptor dsd;
  dsd.set_name(data_source_type_name);

  auto* enabled = new std::atomic<bool>(false);

  auto factory = [enabled]() {
    return std::unique_ptr<perfetto::DataSourceBase>(
        new ShlibDataSource(enabled));
  };

  std::unique_ptr<perfetto::internal::DataSourceTypeState> new_static_state(
      new perfetto::internal::DataSourceTypeState);

  bool success = new_static_state->Register(
      dsd, factory, perfetto::BufferExhaustedPolicy::kDrop,
      /*create_custom_tls_fn=*/nullptr,
      /*create_incremental_state_fn=*/nullptr);
  if (success) {
    enabled_ptr->store(enabled);
    return reinterpret_cast<struct perfetto_ds_type_impl*>(
        new_static_state.release());
  }
  return nullptr;
}

struct perfetto_ds_tracer_iterator perfetto_ds_type_impl_trace_iterate_start(
    struct perfetto_ds_type_impl* ds_type_impl,
    struct perfetto_ds_type_tls_impl** ds_type_tls_impl) {
  auto* static_state =
      reinterpret_cast<perfetto::internal::DataSourceTypeState*>(ds_type_impl);
  auto** tls =
      reinterpret_cast<perfetto::internal::DataSourceThreadLocalState**>(
          ds_type_tls_impl);
  struct perfetto_ds_tracer_iterator ret = {0, nullptr};
  // XXX double check that relaxed is ok. It is for C++.
  uint32_t cached_instances =
      static_state->ValidInstances()->load(std::memory_order_relaxed);
  if (!cached_instances) {
    return ret;
  }
  bool res = static_state->TracePrologue<DataSourceTraits>(tls);
  if (!res) {
    return ret;
  }
  perfetto::internal::DataSourceTypeState::InstancesIterator ii =
      static_state->StartIteration</*Traits=*/TracePointTraits>(
          cached_instances, *tls, static_state);
  ret.inst_id = ii.i;
  (*tls)->root_tls->cached_instances = ii.cached_instances;
  ret.tracer = reinterpret_cast<struct perfetto_ds_tracer_impl*>(ii.instance);
  if (!ret.tracer) {
    static_state->TraceEpilogue(*tls);
  }
  return ret;
}

void perfetto_ds_type_impl_trace_iterate_next(
    struct perfetto_ds_type_impl* ds_type_impl,
    struct perfetto_ds_type_tls_impl* ds_type_tls_impl,
    struct perfetto_ds_tracer_iterator* iterator) {
  auto* static_state =
      reinterpret_cast<perfetto::internal::DataSourceTypeState*>(ds_type_impl);
  auto* tls = reinterpret_cast<perfetto::internal::DataSourceThreadLocalState*>(
      ds_type_tls_impl);

  perfetto::internal::DataSourceTypeState::InstancesIterator ii;
  ii.i = iterator->inst_id;
  ii.cached_instances = tls->root_tls->cached_instances;
  ii.instance =
      reinterpret_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
          iterator->tracer);

  static_state->NextIteration</*Traits=*/TracePointTraits>(&ii, tls,
                                                           static_state);

  iterator->inst_id = ii.i;
  iterator->tracer =
      reinterpret_cast<struct perfetto_ds_tracer_impl*>(ii.instance);

  if (!iterator->tracer) {
    static_state->TraceEpilogue(tls);
  }
}

struct PerfettoStreamWriter perfetto_ds_tracer_impl_new_packet(
    struct perfetto_ds_tracer_impl* tls_inst) {
  auto message_handle =
      reinterpret_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
          tls_inst)
          ->trace_writer->NewTracePacket();
  struct PerfettoStreamWriter ret;
  auto* sw = message_handle.StealStreamWriter();
  ret.impl = reinterpret_cast<PerfettoStreamWriterImpl*>(sw);
  perfetto::UpdateStreamWriter(*sw, &ret);
  return ret;
}

void perfetto_ds_tracer_impl_finish_packet(
    struct perfetto_ds_tracer_impl* tls_inst,
    struct PerfettoStreamWriter* w) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
  reinterpret_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
      tls_inst)
      ->trace_writer->FinishTracePacket();
}
