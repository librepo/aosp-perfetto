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
#include "perfetto/tracing/internal/basic_types.h"
#include "protos/perfetto/common/data_source_descriptor.gen.h"
#include "protos/perfetto/config/data_source_config.gen.h"
#include "src/shared_lib/stream_writer.h"

namespace {

using ::perfetto::internal::DataSourceInstanceThreadLocalState;
using ::perfetto::internal::DataSourceThreadLocalState;
using ::perfetto::internal::DataSourceTypeState;

thread_local DataSourceThreadLocalState*
    g_tls_cache[perfetto::internal::kMaxDataSources];

struct ShlibDataSourceType {
  // Instance lifecycle callbacks.
  PerfettoDsTypeOnSetupCb on_setup_cb = nullptr;
  PerfettoDsTypeOnStartCb on_start_cb = nullptr;
  PerfettoDsTypeOnStopCb on_stop_cb = nullptr;

  // These are called to create/delete custom thread-local instance state.
  PerfettoDsTypeOnCreateCustomState on_create_tls_cb = nullptr;
  PerfettoDsTypeOnDeleteCustomState on_delete_tls_cb = nullptr;

  // These are called to create/delete custom thread-local instance incremental
  // state.
  PerfettoDsTypeOnCreateCustomState on_create_incr_cb = nullptr;
  PerfettoDsTypeOnDeleteCustomState on_delete_incr_cb = nullptr;

  // Passed to all the callbacks as the `user_arg` param.
  void* cb_user_arg;

  DataSourceTypeState state;
  std::atomic<bool> enabled = ATOMIC_VAR_INIT(false);
  std::mutex mu;
  // Guarded by mu
  std::bitset<perfetto::internal::kMaxDataSourceInstances> enabled_instances;

  bool IsRegistered() {
    return state.GetDataSourceStaticState()->index !=
           perfetto::internal::kMaxDataSources;
  }
};

class ShlibDataSource : public perfetto::DataSourceBase {
 public:
  explicit ShlibDataSource(ShlibDataSourceType* type) : type_(*type) {}

  void OnSetup(const SetupArgs& args) override {
    if (type_.on_setup_cb) {
      std::vector<uint8_t> serialized_config = args.config->SerializeAsArray();
      inst_ctx_ = type_.on_setup_cb(
          args.internal_instance_index, serialized_config.data(),
          serialized_config.size(), type_.cb_user_arg);
    }
    std::lock_guard<std::mutex> lock(type_.mu);
    const bool was_enabled = type_.enabled_instances.any();
    type_.enabled_instances.set(args.internal_instance_index);
    if (!was_enabled && type_.enabled_instances.any()) {
      type_.enabled.store(true, std::memory_order_release);
    }
  }

  void OnStart(const StartArgs& args) override {
    if (type_.on_start_cb) {
      type_.on_start_cb(args.internal_instance_index, type_.cb_user_arg,
                        inst_ctx_);
    }
  }

  void OnStop(const StopArgs& args) override {
    if (type_.on_stop_cb) {
      type_.on_stop_cb(
          args.internal_instance_index, type_.cb_user_arg, inst_ctx_,
          const_cast<PerfettoDsTypeOnStopArgs*>(
              reinterpret_cast<const PerfettoDsTypeOnStopArgs*>(&args)));
    }

    std::lock_guard<std::mutex> lock(type_.mu);
    type_.enabled_instances.reset(args.internal_instance_index);
    if (type_.enabled_instances.none()) {
      type_.enabled.store(false, std::memory_order_release);
    }
  }

  const ShlibDataSourceType& type() const { return type_; }

  void* inst_ctx() const { return inst_ctx_; }

 private:
  ShlibDataSourceType& type_;
  void* inst_ctx_ = nullptr;
};

struct DataSourceTraits {
  static DataSourceThreadLocalState* GetDataSourceTLS(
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
  using TracePointData = DataSourceTypeState*;
  static constexpr std::atomic<uint32_t>* GetActiveInstances(TracePointData s) {
    return s->ValidInstances();
  }
};

DataSourceInstanceThreadLocalState::ObjectWithDeleter CreateShlibTls(
    DataSourceInstanceThreadLocalState* tls_inst,
    uint32_t inst_idx,
    void* ctx) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ctx);

  void* custom_state = ds_type->on_create_tls_cb(
      inst_idx, reinterpret_cast<PerfettoDsTracerImpl*>(tls_inst),
      ds_type->cb_user_arg);
  return DataSourceInstanceThreadLocalState::ObjectWithDeleter(
      custom_state, ds_type->on_delete_tls_cb);
}

DataSourceInstanceThreadLocalState::ObjectWithDeleter
CreateShlibIncrementalState(DataSourceInstanceThreadLocalState* tls_inst,
                            uint32_t inst_idx,
                            void* ctx) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ctx);

  void* custom_state = ds_type->on_create_incr_cb(
      inst_idx, reinterpret_cast<PerfettoDsTracerImpl*>(tls_inst),
      ds_type->cb_user_arg);
  return DataSourceInstanceThreadLocalState::ObjectWithDeleter(
      custom_state, ds_type->on_delete_incr_cb);
}

}  // namespace

std::atomic<bool> perfetto_atomic_false = ATOMIC_VAR_INIT(false);

struct PerfettoDsTypeImpl* PerfettoDsTypeImplCreate() {
  return reinterpret_cast<struct PerfettoDsTypeImpl*>(new ShlibDataSourceType);
}

void PerfettoDsTypeImplSetOnSetupCallback(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PerfettoDsTypeOnSetupCb cb) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->on_setup_cb = cb;
}

void PerfettoDsTypeImplSetOnStartCallback(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PerfettoDsTypeOnStartCb cb) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->on_start_cb = cb;
}

void PerfettoDsTypeImplSetOnStopCallback(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PerfettoDsTypeOnStopCb cb) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->on_stop_cb = cb;
}

void PerfettoDsTypeImplSetOnCreateTls(struct PerfettoDsTypeImpl* ds_type_impl,
                                      PerfettoDsTypeOnCreateCustomState cb) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->on_create_tls_cb = cb;
}

void PerfettoDsTypeImplSetOnDeleteTls(struct PerfettoDsTypeImpl* ds_type_impl,
                                      PerfettoDsTypeOnDeleteCustomState cb) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->on_delete_tls_cb = cb;
}

void PerfettoDsTypeImplSetOnCreateIncr(struct PerfettoDsTypeImpl* ds_type_impl,
                                       PerfettoDsTypeOnCreateCustomState cb) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->on_create_incr_cb = cb;
}

void PerfettoDsTypeImplSetOnDeleteIncr(struct PerfettoDsTypeImpl* ds_type_impl,
                                       PerfettoDsTypeOnDeleteCustomState cb) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->on_delete_incr_cb = cb;
}

void PerfettoDsTypeImplSetCbUserArg(struct PerfettoDsTypeImpl* ds_type_impl,
                                    void* user_arg) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  PERFETTO_CHECK(!ds_type->IsRegistered());
  ds_type->cb_user_arg = user_arg;
}

bool PerfettoDsTypeImplRegister(struct PerfettoDsTypeImpl* ds_type_impl,
                                PERFETTO_ATOMIC(PERFETTO_ATOMIC(bool) *) *
                                    enabled_ptr,
                                void* descriptor,
                                size_t descriptor_size) {
  perfetto::DataSourceDescriptor dsd;
  dsd.ParseFromArray(descriptor, descriptor_size);

  std::unique_ptr<ShlibDataSourceType> data_source_type(
      reinterpret_cast<ShlibDataSourceType*>(ds_type_impl));

  ShlibDataSourceType* data_source_type_ptr = data_source_type.get();

  auto factory = [data_source_type_ptr]() {
    return std::unique_ptr<perfetto::DataSourceBase>(
        new ShlibDataSource(data_source_type_ptr));
  };

  DataSourceTypeState::CreateCustomTlsFn create_custom_tls_fn = nullptr;
  DataSourceTypeState::CreateIncrementalStateFn create_incremental_state_fn =
      nullptr;
  void* cb_ctx = nullptr;
  if (data_source_type->on_create_incr_cb &&
      data_source_type->on_delete_incr_cb) {
    create_incremental_state_fn = CreateShlibIncrementalState;
    cb_ctx = data_source_type.get();
  }
  if (data_source_type->on_create_tls_cb &&
      data_source_type->on_delete_tls_cb) {
    create_custom_tls_fn = CreateShlibTls;
    cb_ctx = data_source_type.get();
  }

  bool success = data_source_type->state.Register(
      dsd, factory, perfetto::BufferExhaustedPolicy::kDrop,
      create_custom_tls_fn, create_incremental_state_fn, cb_ctx);
  if (!success) {
    return false;
  }
  enabled_ptr->store(&data_source_type->enabled, std::memory_order_relaxed);
  (void)data_source_type.release();
  return true;
}

void PerfettoDsTypeImplUpdateDescriptor(struct PerfettoDsTypeImpl* ds_type_impl,
                                        void* descriptor,
                                        size_t descriptor_size) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  perfetto::DataSourceDescriptor dsd;
  dsd.ParseFromArray(descriptor, descriptor_size);

  ds_type->state.UpdateDescriptor(dsd);
}

PerfettoDsTypeAsyncStopper* PerfettoDsTypeOnStopArgsPostpone(
    PerfettoDsTypeOnStopArgs* args) {
  auto* cb = new std::function<void()>();
  *cb = reinterpret_cast<const ShlibDataSource::StopArgs*>(args)
            ->HandleStopAsynchronously();
  return reinterpret_cast<PerfettoDsTypeAsyncStopper*>(cb);
}

void PerfettoDsTypeStopDone(PerfettoDsTypeAsyncStopper* stopper) {
  auto* cb = reinterpret_cast<std::function<void()>*>(stopper);
  (*cb)();
  delete cb;
}

void* PerfettoDsTypeImplGetInstanceLocked(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PerfettoInstanceIndex idx) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  auto* internal_state = ds_type->state.GetDataSourceStaticState()->TryGet(idx);
  if (!internal_state) {
    return nullptr;
  }
  std::unique_lock<std::recursive_mutex> lock(internal_state->lock);
  auto* data_source =
      static_cast<ShlibDataSource*>(internal_state->data_source.get());
  if (&data_source->type() != ds_type) {
    // The data source instance has been destroyed and recreated as a different
    // type while we where tracing.
    return nullptr;
  }
  void* inst_ctx = data_source->inst_ctx();
  if (inst_ctx != nullptr) {
    lock.release();
  }
  return inst_ctx;
}

void PerfettoDsTypeImplReleaseInstanceLocked(
    struct PerfettoDsTypeImpl* ds_type_impl,
    PerfettoInstanceIndex idx) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  auto* internal_state = ds_type->state.GetDataSourceStaticState()->TryGet(idx);
  PERFETTO_CHECK(internal_state);
  internal_state->lock.unlock();
}

void* PerfettoDsTypeImplGetCustomTls(struct PerfettoDsTypeImpl*,
                                     struct PerfettoDsTracerImpl* tracer,
                                     PerfettoInstanceIndex) {
  auto* tls_inst =
      reinterpret_cast<DataSourceInstanceThreadLocalState*>(tracer);

  PERFETTO_DCHECK(tls_inst->data_source_custom_tls);
  return tls_inst->data_source_custom_tls.get();
}

void* PerfettoDsTypeImplGetIncrementalState(
    struct PerfettoDsTypeImpl* ds_type_impl,
    struct PerfettoDsTracerImpl* tracer,
    PerfettoInstanceIndex idx) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  auto* tls_inst =
      reinterpret_cast<DataSourceInstanceThreadLocalState*>(tracer);

  // Recreate incremental state data if it has been reset by the service.
  if (tls_inst->incremental_state_generation !=
      ds_type->state.GetDataSourceStaticState()
          ->incremental_state_generation.load(std::memory_order_relaxed)) {
    tls_inst->incremental_state.reset();
    tls_inst->incremental_state =
        ds_type->state.CreateIncrementalState(tls_inst, idx);
  }
  return tls_inst->incremental_state.get();
}

struct PerfettoDsTypeImplTracerIterator PerfettoDsTypeImplTraceIterateStart(
    struct PerfettoDsTypeImpl* ds_type_impl) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  DataSourceThreadLocalState** tls =
      &g_tls_cache[ds_type->state.GetDataSourceStaticState()->index];

  struct PerfettoDsTypeImplTracerIterator ret = {0, nullptr, nullptr};
  uint32_t cached_instances =
      ds_type->state.ValidInstances()->load(std::memory_order_relaxed);
  if (!cached_instances) {
    return ret;
  }
  bool res = ds_type->state.TracePrologue<DataSourceTraits>(tls);
  if (!res) {
    return ret;
  }
  DataSourceTypeState::InstancesIterator ii =
      ds_type->state.StartIteration</*Traits=*/TracePointTraits>(
          cached_instances, *tls, &ds_type->state);
  ret.inst_id = ii.i;
  (*tls)->root_tls->cached_instances = ii.cached_instances;
  ret.tracer = reinterpret_cast<struct PerfettoDsTracerImpl*>(ii.instance);
  if (!ret.tracer) {
    ds_type->state.TraceEpilogue(*tls);
  }

  ret.tls = reinterpret_cast<struct PerfettoDsTypeTlsImpl*>(*tls);
  return ret;
}

void PerfettoDsTypeImplTraceIterateNext(
    struct PerfettoDsTypeImpl* ds_type_impl,
    struct PerfettoDsTypeImplTracerIterator* iterator) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  auto* tls = reinterpret_cast<DataSourceThreadLocalState*>(iterator->tls);

  DataSourceTypeState::InstancesIterator ii;
  ii.i = iterator->inst_id;
  ii.cached_instances = tls->root_tls->cached_instances;
  ii.instance =
      reinterpret_cast<DataSourceInstanceThreadLocalState*>(iterator->tracer);

  ds_type->state.NextIteration</*Traits=*/TracePointTraits>(&ii, tls,
                                                            &ds_type->state);

  iterator->inst_id = ii.i;
  tls->root_tls->cached_instances = ii.cached_instances;
  iterator->tracer =
      reinterpret_cast<struct PerfettoDsTracerImpl*>(ii.instance);

  if (!iterator->tracer) {
    ds_type->state.TraceEpilogue(tls);
  }
}

void PerfettoDsTypeImplTraceIterateBreak(
    struct PerfettoDsTypeImpl* ds_type_impl,
    struct PerfettoDsTypeImplTracerIterator* iterator) {
  auto* ds_type = reinterpret_cast<ShlibDataSourceType*>(ds_type_impl);
  auto* tls = reinterpret_cast<DataSourceThreadLocalState*>(iterator->tls);

  ds_type->state.TraceEpilogue(tls);
}

struct PerfettoStreamWriter PerfettoDsTracerImplNewPacket(
    struct PerfettoDsTracerImpl* tracer) {
  auto* tls_inst =
      reinterpret_cast<DataSourceInstanceThreadLocalState*>(tracer);

  auto message_handle = tls_inst->trace_writer->NewTracePacket();
  struct PerfettoStreamWriter ret;
  protozero::ScatteredStreamWriter* sw = message_handle.TakeStreamWriter();
  ret.impl = reinterpret_cast<PerfettoStreamWriterImpl*>(sw);
  perfetto::UpdateStreamWriter(*sw, &ret);
  return ret;
}

void PerfettoDsTracerImplFinishPacket(struct PerfettoDsTracerImpl* tracer,
                                      struct PerfettoStreamWriter* w) {
  auto* tls_inst =
      reinterpret_cast<DataSourceInstanceThreadLocalState*>(tracer);
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);

  sw->set_write_ptr(w->write_ptr);
  tls_inst->trace_writer->FinishTracePacket();
}

void PerfettoDsTracerImplFlush(struct PerfettoDsTracerImpl* tracer,
                               PerfettoDsTracerOnFlushCb cb,
                               void* ctx) {
  auto* tls_inst =
      reinterpret_cast<DataSourceInstanceThreadLocalState*>(tracer);

  std::function<void()> fn;
  if (cb != nullptr) {
    fn = [ctx, cb]() { cb(ctx); };
  }
  tls_inst->trace_writer->Flush(fn);
}
