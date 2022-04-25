#include "perfetto/c_sdk/abi/stream_writer.h"
#include "perfetto/c_sdk/perfetto_c.h"

#include <atomic>

#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/tracing/backend_type.h"
#include "perfetto/tracing/data_source.h"
#include "perfetto/tracing/tracing.h"
#include "protos/perfetto/common/data_source_descriptor.gen.h"
#include "protos/perfetto/config/trace_config.gen.h"
#include "src/c_sdk/stream_writer.h"

namespace {

class CustomDataSource : public perfetto::DataSourceBase {
 public:
  explicit CustomDataSource(struct perfetto_data_source_state* ds_state_ptr)
      : ds_state_(*ds_state_ptr) {
    ds_state_.instances = 0;
  }

  void OnSetup(const SetupArgs& args) override {
    ds_state_.instances.fetch_or(1 << args.internal_instance_index,
                                 std::memory_order_relaxed);
    // Use this callback to apply any custom configuration to your data source
    // based on the TraceConfig in SetupArgs.
  }

  // Optional callbacks for tracking the lifecycle of the data source.
  void OnStart(const StartArgs&) override {}
  void OnStop(const StopArgs& args) override {
    const uint32_t mask = ~(1 << args.internal_instance_index);
    ds_state_.instances.fetch_and(mask, std::memory_order_relaxed);
  }

 private:
  struct perfetto_data_source_state& ds_state_;
};

}  // namespace

struct perfetto_global_state perfetto_global_state;

thread_local struct perfetto_global_tls_state perfetto_global_tls_state;

void perfetto_init(uint32_t backends) {
  perfetto::TracingInitArgs args;
  if (backends & PERFETTO_BACKEND_IN_PROCESS) {
    args.backends |= perfetto::kInProcessBackend;
  }
  if (backends & PERFETTO_BACKEND_SYSTEM) {
    args.backends |= perfetto::kSystemBackend;
  }
  perfetto::Tracing::Initialize(args);

  auto* tracing_impl = perfetto::internal::TracingMuxer::Get();
  perfetto_global_state.generation = &tracing_impl->generation();
}

bool perfetto_ds_register(struct perfetto_data_source_state* ds_state_ptr,
                          const char* data_source_name) {
  // Register our custom data source. Only the name is required, but other
  // properties can be advertised too.
  perfetto::DataSourceDescriptor dsd;
  dsd.set_name(data_source_name);

  auto* tracing_impl = perfetto::internal::TracingMuxer::Get();
  auto factory = [ds_state_ptr]() {
    return std::unique_ptr<perfetto::DataSourceBase>(
        new CustomDataSource(ds_state_ptr));
  };

  std::unique_ptr<perfetto::internal::DataSourceStaticState> new_static_state(
      new perfetto::internal::DataSourceStaticState);

  bool success =
      tracing_impl->RegisterDataSource(dsd, factory, new_static_state.get());
  if (success) {
    ds_state_ptr->internal = new_static_state.release();
  }
  return success;
}

void perfetto_global_tls_init() {
  auto* tracing_impl = perfetto::internal::TracingMuxer::Get();
  perfetto::internal::TracingTLS* root_tls =
      tracing_impl->GetOrCreateTracingTLS();
  if (perfetto_global_tls_state.is_in_trace_point == nullptr) {
    perfetto_global_tls_state.is_in_trace_point = &root_tls->is_in_trace_point;
  }
}

void perfetto_ds_tls_init(
    const struct perfetto_data_source_state* ds_state_ptr,
    struct perfetto_data_source_tls_state* ds_tls_state_ptr) {
  auto* internal_ds_tls_state =
      static_cast<perfetto::internal::DataSourceThreadLocalState*>(
          ds_tls_state_ptr->internal);
  if (internal_ds_tls_state != nullptr) {
    return;
  }

  auto& internal_ds_state =
      *static_cast<perfetto::internal::DataSourceStaticState*>(
          ds_state_ptr->internal);

  auto* tracing_impl = perfetto::internal::TracingMuxer::Get();
  perfetto::internal::TracingTLS* root_tls =
      tracing_impl->GetOrCreateTracingTLS();

  internal_ds_tls_state = &root_tls->data_sources_tls[internal_ds_state.index];
  // The per-type TLS is either zero-initialized or must have been initialized
  // for this specific data source type.
  assert(!internal_ds_tls_state->static_state ||
         internal_ds_tls_state->static_state->index == internal_ds_state.index);

  // We keep re-initializing as the initialization is idempotent and not worth
  // the code for extra checks.
  internal_ds_tls_state->static_state = &internal_ds_state;
  assert(!internal_ds_tls_state->root_tls ||
         internal_ds_tls_state->root_tls == root_tls);
  internal_ds_tls_state->root_tls = root_tls;

  ds_tls_state_ptr->internal = internal_ds_tls_state;
}

void perfetto_ds_tls_reconcile_generation(
    struct perfetto_data_source_tls_state* ds_tls_state_ptr) {
  auto* tracing_impl = perfetto::internal::TracingMuxer::Get();
  uint32_t new_generation =
      tracing_impl->generation().load(std::memory_order_acquire);
  tracing_impl->DestroyStoppedTraceWritersForCurrentThread();

  auto* internal_ds_tls_state =
      static_cast<perfetto::internal::DataSourceThreadLocalState*>(
          ds_tls_state_ptr->internal);
  if (internal_ds_tls_state == nullptr) {
    return;
  }
  PERFETTO_DCHECK(
      PERFETTO_MAX_DATA_SOURCE_INSTANCES ==
      perfetto::base::ArraySize(ds_tls_state_ptr->internal_instances));
  for (size_t i = 0; i < PERFETTO_MAX_DATA_SOURCE_INSTANCES; i++) {
    if (!internal_ds_tls_state->per_instance[i].trace_writer) {
      ds_tls_state_ptr->internal_instances[i] = nullptr;
    }
  }
  ds_tls_state_ptr->generation = new_generation;
}

static_assert(perfetto::internal::kMaxDataSourceInstances ==
                  PERFETTO_MAX_DATA_SOURCE_INSTANCES,
              "Max data source instance inconsistency.");

void* perfetto_ds_instance_tls_init(
    const struct perfetto_data_source_state* ds_state_ptr,
    struct perfetto_data_source_tls_state* ds_tls_state_ptr,
    uint32_t instance_id) {
  auto& internal_state =
      *static_cast<perfetto::internal::DataSourceStaticState*>(
          ds_state_ptr->internal);
  auto* tls_state =
      static_cast<perfetto::internal::DataSourceThreadLocalState*>(
          ds_tls_state_ptr->internal);
  perfetto::internal::DataSourceState* instance_state =
      reinterpret_cast<perfetto::internal::DataSourceState*>(
          &internal_state.instances[instance_id]);
  auto* tracing_impl = perfetto::internal::TracingMuxer::Get();

  // Even if we passed the check above, the DataSourceInstance might be
  // still destroyed concurrently while this code runs. The code below is
  // designed to deal with such race, as follows:
  // - We don't access the user-defined data source instance state. The only
  //   bits of state we use are |backend_id| and |buffer_id|.
  // - Beyond those two integers, we access only the TraceWriter here. The
  //   TraceWriter is always safe because it lives on the TLS.
  // - |instance_state| is backed by static storage, so the pointer is
  //   always valid, even after the data source instance is destroyed.
  // - In the case of a race-on-destruction, we'll still see the latest
  //   backend_id and buffer_id and in the worst case keep trying writing
  //   into the tracing shared memory buffer after stopped. But this isn't
  //   really any worse than the case of the stop IPC being delayed by the
  //   kernel scheduler. The tracing service is robust against data commit
  //   attemps made after tracing is stopped.
  // There is a theoretical race that would case the wrong behavior w.r.t
  // writing data in the wrong buffer, but it's so rare that we ignore it:
  // if the data source is stopped and started kMaxDataSourceInstances
  // times (so that the same id is recycled) while we are in this function,
  // we might end up reusing the old data source's backend_id and buffer_id
  // for the new one, because we don't see the generation change past this
  // point. But stopping and starting tracing (even once) takes so much
  // handshaking to make this extremely unrealistic.
  perfetto::internal::DataSourceInstanceThreadLocalState& tls_inst =
      tls_state->per_instance[instance_id];
  if (PERFETTO_UNLIKELY(!tls_inst.trace_writer)) {
    // Here we need an acquire barrier, which matches the release-store made
    // by TracingMuxerImpl::SetupDataSource(), to ensure that the backend_id
    // and buffer_id are consistent.
    uint32_t instances =
        internal_state.valid_instances.load(std::memory_order_acquire);
    instance_state = internal_state.TryGetCached(instances, instance_id);
    if (!instance_state || !instance_state->trace_lambda_enabled)
      return nullptr;
    tls_inst.muxer_id_for_testing = instance_state->muxer_id_for_testing;
    tls_inst.backend_id = instance_state->backend_id;
    tls_inst.backend_connection_id = instance_state->backend_connection_id;
    tls_inst.buffer_id = instance_state->buffer_id;
    tls_inst.data_source_instance_id = instance_state->data_source_instance_id;
    tls_inst.is_intercepted = instance_state->interceptor_id != 0;
    tls_inst.trace_writer = tracing_impl->CreateTraceWriter(
        &internal_state, instance_id, instance_state,
        perfetto::BufferExhaustedPolicy::kDrop);
    // XXX Support for incremental state.

    // Even in the case of out-of-IDs, SharedMemoryArbiterImpl returns a
    // NullTraceWriter. The returned pointer should never be null.
    assert(tls_inst.trace_writer);
  }
  return &tls_inst;
}

struct protozero_stream_writer perfetto_ds_new_packet(
    struct perfetto_tracer tracer) {
  auto message_handle =
      static_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
          tracer.internal)
          ->trace_writer->NewTracePacket();
  struct protozero_stream_writer ret;
  auto* sw = message_handle.StealStreamWriter();
  ret.impl = reinterpret_cast<protozero_stream_writer_impl*>(sw);
  perfetto::c_sdk::UpdateStreamWriter(*sw, &ret);
  return ret;
}

void perfetto_ds_finish_packet(struct perfetto_tracer tracer,
                               struct protozero_stream_writer* w) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
  return static_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
             tracer.internal)
      ->trace_writer->FinishTracePacket();
}

struct protozero_stream_writer protozero_heap_buffer_init_internal(
    struct protozero_heap_buffer* buf) {
  auto* shb = new protozero::ScatteredHeapBuffer(4096, 4096);
  auto* sw = new protozero::ScatteredStreamWriter(shb);
  shb->set_writer(sw);
  buf->impl = shb;

  struct protozero_stream_writer ret;
  ret.impl = reinterpret_cast<protozero_stream_writer_impl*>(sw);
  perfetto::c_sdk::UpdateStreamWriter(*sw, &ret);
  return ret;
}

struct protozero_owned_buffer protozero_heap_buffer_delete(
    struct protozero_heap_buffer* buf,
    struct protozero_stream_writer* w) {
  auto* shb = static_cast<protozero::ScatteredHeapBuffer*>(buf->impl);
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
  std::vector<uint8_t> data = shb->StitchSlices();
  void* ret = malloc(data.size());
  memcpy(ret, data.data(), data.size());
  delete sw;
  delete shb;
  return {ret, data.size()};
}

struct perfetto_tracing_session perfetto_tracing_session_new(uint32_t backend) {
  auto tracing_session =
      perfetto::Tracing::NewTrace(static_cast<perfetto::BackendType>(backend));
  return {tracing_session.release()};
}

void perfetto_tracing_session_setup(struct perfetto_tracing_session session,
                                    void* cfg_begin,
                                    size_t cfg_len) {
  auto* ts = static_cast<perfetto::TracingSession*>(session.impl);
  perfetto::TraceConfig cfg;
  cfg.ParseFromArray(cfg_begin, cfg_len);
  ts->Setup(cfg);
}

void perfetto_tracing_session_start(struct perfetto_tracing_session session) {
  auto* ts = static_cast<perfetto::TracingSession*>(session.impl);
  ts->Start();
}

void perfetto_tracing_session_start_blocking(
    struct perfetto_tracing_session session) {
  auto* ts = static_cast<perfetto::TracingSession*>(session.impl);
  ts->StartBlocking();
}

void perfetto_tracing_session_stop(struct perfetto_tracing_session session) {
  auto* ts = static_cast<perfetto::TracingSession*>(session.impl);
  ts->Stop();
}

void perfetto_tracing_session_stop_blocking(
    struct perfetto_tracing_session session) {
  auto* ts = static_cast<perfetto::TracingSession*>(session.impl);
  ts->StopBlocking();
}

struct protozero_owned_buffer perfetto_tracing_session_read_trace_blocking(
    struct perfetto_tracing_session session) {
  auto* ts = static_cast<perfetto::TracingSession*>(session.impl);
  std::vector<char> data = ts->ReadTraceBlocking();
  void* ret = malloc(data.size());
  memcpy(ret, data.data(), data.size());
  return {ret, data.size()};
}

void perfetto_tracing_session_delete(struct perfetto_tracing_session session) {
  auto* ts = static_cast<perfetto::TracingSession*>(session.impl);
  delete ts;
}
