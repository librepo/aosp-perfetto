#include "perfetto/public/perfetto_c.h"

#include <atomic>
#include <bitset>

#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/tracing/backend_type.h"
#include "perfetto/tracing/buffer_exhausted_policy.h"
#include "perfetto/tracing/data_source.h"
#include "perfetto/tracing/tracing.h"
#include "protos/perfetto/common/data_source_descriptor.gen.h"
#include "protos/perfetto/config/trace_config.gen.h"
#include "src/shared_lib/stream_writer.h"

namespace {

class CustomDataSource : public perfetto::DataSourceBase {
 public:
  explicit CustomDataSource(struct perfetto_data_source_state* ds_state_ptr)
      : ds_state_(*ds_state_ptr) {}

  void OnSetup(const SetupArgs& args) override {
    // XXX Call custom user callback
    std::lock_guard<std::mutex> lock(mu_);
    const bool was_enabled = enabled_instances_.any();
    enabled_instances_.set(args.internal_instance_index);
    if (!was_enabled && enabled_instances_.any()) {
      std::atomic<bool>* enabled =
          ds_state_.enabled.load(std::memory_order_relaxed);
      enabled->store(true, std::memory_order_release);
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
      std::atomic<bool>* enabled =
          ds_state_.enabled.load(std::memory_order_relaxed);
      enabled->store(false, std::memory_order_release);
    }
  }

 private:
  struct perfetto_data_source_state& ds_state_;
  std::mutex mu_;
  // Guarded by mu_
  std::bitset<perfetto::internal::kMaxDataSourceInstances> enabled_instances_;
};

struct Context {
  Context(perfetto::internal::DataSourceStaticState*,
          perfetto::internal::DataSourceInstanceThreadLocalState*,
          uint32_t) {}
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

PERFETTO_ATOMIC(bool) perfetto_disabled = ATOMIC_VAR_INIT(false);

void perfetto_init(uint32_t backends) {
  perfetto::TracingInitArgs args;
  if (backends & PERFETTO_BACKEND_IN_PROCESS) {
    args.backends |= perfetto::kInProcessBackend;
  }
  if (backends & PERFETTO_BACKEND_SYSTEM) {
    args.backends |= perfetto::kSystemBackend;
  }
  perfetto::Tracing::Initialize(args);
}

bool perfetto_ds_register(struct perfetto_data_source_state* ds_state,
                          const char* data_source_name) {
  // XXX other properties could be set by the caller.
  perfetto::DataSourceDescriptor dsd;
  dsd.set_name(data_source_name);

  auto factory = [ds_state]() {
    return std::unique_ptr<perfetto::DataSourceBase>(
        new CustomDataSource(ds_state));
  };

  std::unique_ptr<perfetto::internal::DataSourceTypeState> new_static_state(
      new perfetto::internal::DataSourceTypeState);

  bool success = new_static_state->Register(
      dsd, factory, perfetto::BufferExhaustedPolicy::kDrop);
  if (success) {
    ds_state->internal = new_static_state.release();
    ds_state->enabled.store(new std::atomic<bool>(false));
  }
  return success;
}

struct perfetto_internal_iterator perfetto_internal_iterator_initialize(
    struct perfetto_data_source_state* ds_state,
    struct perfetto_data_source_tls_state* tls_state) {
  auto* static_state =
      reinterpret_cast<perfetto::internal::DataSourceTypeState*>(
          ds_state->internal);
  auto** tls =
      reinterpret_cast<perfetto::internal::DataSourceThreadLocalState**>(
          &tls_state->internal);
  struct perfetto_internal_iterator ret = {0, 0, nullptr, nullptr};
  // XXX double check that relaxed is ok. It is for C++.
  uint32_t cached_instances =
      static_state->ValidInstances()->load(std::memory_order_relaxed);
  if (!cached_instances) {
    return ret;
  }
  bool res = static_state->TracePreamble<DataSourceTraits>(tls);
  if (!res) {
    return ret;
  }
  perfetto::internal::DataSourceTypeState::InstancesIterator ii =
      static_state
          ->StartIteration</*TlsStateType=*/void, /*IncrementalStateType=*/void,
                           /*Context=*/Context, /*Traits=*/TracePointTraits>(
              cached_instances, *tls, static_state);
  ret.cached_instances = ii.instances;
  ret.ds_state = ii.ds_state;
  ret.next_i = ii.i;
  ret.tls_inst = ii.tls_inst;
  if (!ret.tls_inst) {
    (*tls)->root_tls->is_in_trace_point = false;
  }
  return ret;
}

void perfetto_internal_iterate(
    struct perfetto_internal_iterator* iterator,
    struct perfetto_data_source_state* ds_state,
    struct perfetto_data_source_tls_state* tls_state) {
  auto* static_state =
      reinterpret_cast<perfetto::internal::DataSourceTypeState*>(
          ds_state->internal);
  auto** tls =
      reinterpret_cast<perfetto::internal::DataSourceThreadLocalState**>(
          &tls_state->internal);

  perfetto::internal::DataSourceTypeState::InstancesIterator ii;
  ii.ds_state = reinterpret_cast<perfetto::internal::DataSourceState*>(
      iterator->ds_state);
  ii.i = iterator->next_i;
  ii.instances = iterator->cached_instances;
  ii.tls_inst =
      reinterpret_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
          iterator->tls_inst);

  static_state
      ->NextIteration</*TlsStateType=*/void, /*IncrementalStateType=*/void,
                      /*Context=*/Context, /*Traits=*/TracePointTraits>(
          &ii, *tls, static_state);

  iterator->ds_state = ii.ds_state;
  iterator->cached_instances = ii.instances;
  iterator->next_i = ii.i;
  iterator->tls_inst = ii.tls_inst;

  if (!iterator->tls_inst) {
    (*tls)->root_tls->is_in_trace_point = false;
  }
}

struct PerfettoStreamWriter perfetto_ds_new_packet(uint32_t,
                                                   void*,
                                                   void* tls_inst) {
  auto message_handle =
      static_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
          tls_inst)
          ->trace_writer->NewTracePacket();
  struct PerfettoStreamWriter ret;
  auto* sw = message_handle.StealStreamWriter();
  ret.impl = reinterpret_cast<PerfettoStreamWriterImpl*>(sw);
  perfetto::UpdateStreamWriter(*sw, &ret);
  return ret;
}

void perfetto_ds_finish_packet(uint32_t,
                               void*,
                               void* tls_inst,
                               struct PerfettoStreamWriter* w) {
  auto* sw = reinterpret_cast<protozero::ScatteredStreamWriter*>(w->impl);
  sw->set_write_ptr(w->write_ptr);
  return static_cast<perfetto::internal::DataSourceInstanceThreadLocalState*>(
             tls_inst)
      ->trace_writer->FinishTracePacket();
}

struct PerfettoStreamWriter protozero_heap_buffer_init_internal(
    struct protozero_heap_buffer* buf) {
  auto* shb = new protozero::ScatteredHeapBuffer(4096, 4096);
  auto* sw = new protozero::ScatteredStreamWriter(shb);
  shb->set_writer(sw);
  buf->impl = shb;

  struct PerfettoStreamWriter ret;
  ret.impl = reinterpret_cast<PerfettoStreamWriterImpl*>(sw);
  perfetto::UpdateStreamWriter(*sw, &ret);
  return ret;
}

struct protozero_owned_buffer protozero_heap_buffer_delete(
    struct protozero_heap_buffer* buf,
    struct PerfettoStreamWriter* w) {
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
