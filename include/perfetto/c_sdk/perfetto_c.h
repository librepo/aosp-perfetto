#ifndef INCLUDE_PERFETTO_C_SDK_PERFETTO_C_H_
#define INCLUDE_PERFETTO_C_SDK_PERFETTO_C_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <threads.h>

#ifdef __cplusplus
#include <atomic>
/* XXX put into a separate file. */
/* XXX maybe define more functions and consts and name them perfetto. */
using std::atomic_load_explicit;
using std::memory_order_relaxed;
#else
#include <stdatomic.h>
#endif

#include "perfetto/c_sdk/abi/export.h"
#include "perfetto/c_sdk/compiler.h"
#include "perfetto/c_sdk/protozero_message.h"
#include "perfetto/c_sdk/stream_writer.h"

#ifdef __cplusplus
#define PERFETTO_ATOMIC(TYPE) std::atomic<TYPE>
#else
#define PERFETTO_ATOMIC(TYPE) _Atomic(TYPE)
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define PERFETTO_MAX_DATA_SOURCE_INSTANCES UINT32_C(8)

struct perfetto_global_state {
  PERFETTO_ATOMIC(uint32_t) * generation;
};

struct perfetto_global_tls_state {
  bool* is_in_trace_point;
};

struct perfetto_data_source_state {
  PERFETTO_ATOMIC(uint32_t) instances;
  void* internal;
};

struct perfetto_data_source_tls_state {
  void* internal;
  uint32_t generation;
  void* internal_instances[PERFETTO_MAX_DATA_SOURCE_INSTANCES];
};

struct perfetto_tracer {
  void* internal;
};

extern PERFETTO_SDK_EXPORT struct perfetto_global_state perfetto_global_state;

extern PERFETTO_SDK_EXPORT thread_local struct perfetto_global_tls_state
    perfetto_global_tls_state;

// Connects to a previously-initialized perfetto tracing backend for
// in-process. If the in-process backend has not been previously initialized
// it will do so and create the tracing service on a dedicated thread.
#define PERFETTO_BACKEND_IN_PROCESS (1 << 0)

// Connects to the system tracing service (e.g. on Linux/Android/Mac uses a
// named UNIX socket).
#define PERFETTO_BACKEND_SYSTEM (1 << 1)
void PERFETTO_SDK_EXPORT perfetto_init(uint32_t backends);

bool PERFETTO_SDK_EXPORT
perfetto_ds_register(struct perfetto_data_source_state*,
                     const char* data_source_name);

void PERFETTO_SDK_EXPORT perfetto_global_tls_init(void);

void PERFETTO_SDK_EXPORT
perfetto_ds_tls_init(const struct perfetto_data_source_state* ds_state_ptr,
                     struct perfetto_data_source_tls_state* ds_tls_state_ptr);

void PERFETTO_SDK_EXPORT perfetto_ds_tls_reconcile_generation(
    struct perfetto_data_source_tls_state* ds_tls_state_ptr);

static inline bool perfetto_ds_trace(
    const struct perfetto_data_source_state* ds_state_ptr,
    struct perfetto_data_source_tls_state* ds_tls_state_ptr) {
  if (PERFETTO_UNLIKELY(perfetto_global_tls_state.is_in_trace_point == NULL)) {
    perfetto_global_tls_init();
  }
  if (PERFETTO_UNLIKELY(ds_tls_state_ptr->internal == NULL)) {
    perfetto_ds_tls_init(ds_state_ptr, ds_tls_state_ptr);
  }
  // Avoid re-entering the trace point recursively.
  if (PERFETTO_UNLIKELY(*perfetto_global_tls_state.is_in_trace_point)) {
    return false;
  }
  *perfetto_global_tls_state.is_in_trace_point = true;

  // *perfetto_global_state.generation is a global monotonic counter that is
  // incremented every time a tracing session is stopped. We use that as a
  // signal to force a slow-path garbage collection of all the trace writers for
  // the current thread and to destroy the ones that belong to tracing sessions
  // that have ended. This is to avoid having too many TraceWriter instances
  // alive, each holding onto one chunk of the shared memory buffer. Rationale
  // why memory_order_relaxed should be fine:
  // - The TraceWriter object that we use is always constructed and destructed
  //   on the current thread. There is no risk of accessing a half-initialized
  //   TraceWriter (which would be really bad).
  // - In the worst case, in the case of a race on the generation check, we
  //   might end up using a TraceWriter for the same data source that belongs
  //   to a stopped session. This is not really wrong, as we don't give any
  //   guarantee on the global atomicity of the stop. In the worst case the
  //   service will reject the data commit if this arrives too late.
  //
  // XXX if a C++ data source calls
  // tracing_impl->DestroyStoppedTraceWritersForCurrentThread(), we might have a
  // problem, because the trace writers pointed by instances[] will be freed.
  // XXX Figure out a better solution.

  if (ds_tls_state_ptr->generation !=
      atomic_load_explicit(perfetto_global_state.generation,
                           memory_order_relaxed)) {
    perfetto_ds_tls_reconcile_generation(ds_tls_state_ptr);
  }
  return true;
}

void* PERFETTO_SDK_EXPORT perfetto_ds_instance_tls_init(
    const struct perfetto_data_source_state* ds_state_ptr,
    struct perfetto_data_source_tls_state* ds_tls_state_ptr,
    uint32_t instance_id);

static inline struct perfetto_tracer perfetto_ds_instance_trace(
    const struct perfetto_data_source_state* ds_state_ptr,
    struct perfetto_data_source_tls_state* ds_tls_state_ptr,
    uint32_t instance_id) {
  struct perfetto_tracer ret;

  if (PERFETTO_UNLIKELY(ds_tls_state_ptr->internal_instances[instance_id] ==
                        NULL)) {
    ds_tls_state_ptr->internal_instances[instance_id] =
        perfetto_ds_instance_tls_init(ds_state_ptr, ds_tls_state_ptr,
                                      instance_id);
  }
  ret.internal = ds_tls_state_ptr->internal_instances[instance_id];

  return ret;
}

struct protozero_stream_writer PERFETTO_SDK_EXPORT
    perfetto_ds_new_packet(struct perfetto_tracer);

void PERFETTO_SDK_EXPORT
perfetto_ds_finish_packet(struct perfetto_tracer,
                          struct protozero_stream_writer*);

static inline void perfetto_ds_trace_end() {
  *perfetto_global_tls_state.is_in_trace_point = false;
}

/* --- User friendly macros --- */

#define PERFETTO_DATA_SOURCE(NAME)               \
  static struct perfetto_data_source_state NAME; \
  static thread_local struct perfetto_data_source_tls_state NAME##_tls_state

#define PERFETTO_DATA_SOURCE_REGISTER(NAME, str) \
  perfetto_ds_register(&(NAME), str)

struct perfetto_internal_iterator {
  uint32_t cached_instances;
  uint32_t next_i;
  struct perfetto_tracer tracer;
};

static inline void perfetto_internal_iterate(
    struct perfetto_internal_iterator* iterator,
    const struct perfetto_data_source_state* ds_state_ptr,
    struct perfetto_data_source_tls_state* ds_tls_state_ptr) {
  iterator->tracer.internal = NULL;
  for (; iterator->next_i < PERFETTO_MAX_DATA_SOURCE_INSTANCES &&
         iterator->tracer.internal == NULL;
       iterator->next_i++) {
    if (!(iterator->cached_instances & 1 << iterator->next_i))
      continue;
    iterator->tracer = perfetto_ds_instance_trace(
        ds_state_ptr, ds_tls_state_ptr, iterator->next_i);
  }

  if (iterator->tracer.internal == NULL) {
    // The loop is over.
    perfetto_ds_trace_end();
  }
}

static inline struct perfetto_internal_iterator
perfetto_internal_iterator_initialize(
    const struct perfetto_data_source_state* ds_state_ptr,
    struct perfetto_data_source_tls_state* ds_tls_state_ptr) {
  struct perfetto_internal_iterator iterator = {0, 0, {NULL}};
  uint32_t cached_instances;
  bool res;

  // XXX The C++ data source uses relaxed as well, saying that it's ok because
  // even if we get an old value of an instance that's now disabled, the old
  // trace writers are not going to be freed (true). However there's no
  // guarantee that we're going to be able to detect when a data source has been
  // enabled.
  cached_instances =
      atomic_load_explicit(&ds_state_ptr->instances, memory_order_relaxed);
  if (!cached_instances) {
    return iterator;
  }
  res = perfetto_ds_trace(ds_state_ptr, ds_tls_state_ptr);
  if (!res) {
    return iterator;
  }
  iterator.cached_instances = cached_instances;
  perfetto_internal_iterate(&iterator, ds_state_ptr, ds_tls_state_ptr);
  return iterator;
}

#define PERFETTO_DATA_SOURCE_TRACE(NAME, ITERATOR)                            \
  for (struct perfetto_internal_iterator ITERATOR =                           \
           perfetto_internal_iterator_initialize(&(NAME), &NAME##_tls_state); \
       (ITERATOR).tracer.internal != NULL;                                    \
       perfetto_internal_iterate(&(ITERATOR), &(NAME), &NAME##_tls_state))

static inline void perfetto_ds_finish_message(struct perfetto_tracer tracer,
                                              struct protozero_message* msg) {
  protozero_message_finalize(msg);
  perfetto_ds_finish_packet(tracer, &msg->writer->writer);
}

static inline struct protozero_message_writer perfetto_data_source_new_packet(
    struct perfetto_internal_iterator iterator) {
  struct protozero_message_writer ret;
  ret.writer = perfetto_ds_new_packet(iterator.tracer);
  return ret;
}

static inline void perfetto_data_source_finish_packet(
    struct perfetto_internal_iterator iterator,
    struct protozero_message* msg) {
  perfetto_ds_finish_message(iterator.tracer, msg);
}

struct protozero_heap_buffer {
  void* impl;
};

struct protozero_stream_writer PERFETTO_SDK_EXPORT
protozero_heap_buffer_init_internal(struct protozero_heap_buffer*);

static inline struct protozero_message_writer protozero_heap_buffer_init(
    struct protozero_heap_buffer* obj) {
  struct protozero_message_writer ret;
  ret.writer = protozero_heap_buffer_init_internal(obj);
  return ret;
}

struct protozero_owned_buffer {
  // must be manually freed. XXX ugly.
  void* data;
  size_t size;
};

struct protozero_owned_buffer PERFETTO_SDK_EXPORT
protozero_heap_buffer_delete(struct protozero_heap_buffer*,
                             struct protozero_stream_writer*);

struct perfetto_tracing_session {
  void* impl;
};

struct perfetto_tracing_session PERFETTO_SDK_EXPORT
perfetto_tracing_session_new(uint32_t backend);

void PERFETTO_SDK_EXPORT
perfetto_tracing_session_setup(struct perfetto_tracing_session session,
                               void* cfg_begin,
                               size_t cfg_len);

void PERFETTO_SDK_EXPORT
perfetto_tracing_session_start(struct perfetto_tracing_session session);

void PERFETTO_SDK_EXPORT perfetto_tracing_session_start_blocking(
    struct perfetto_tracing_session session);

void PERFETTO_SDK_EXPORT
perfetto_tracing_session_stop(struct perfetto_tracing_session session);

void PERFETTO_SDK_EXPORT
perfetto_tracing_session_stop_blocking(struct perfetto_tracing_session session);

struct protozero_owned_buffer PERFETTO_SDK_EXPORT
perfetto_tracing_session_read_trace_blocking(
    struct perfetto_tracing_session session);

void PERFETTO_SDK_EXPORT
perfetto_tracing_session_delete(struct perfetto_tracing_session session);

#ifdef __cplusplus
}
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif  // INCLUDE_PERFETTO_C_SDK_PERFETTO_C_H_
