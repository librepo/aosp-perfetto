#ifndef INCLUDE_PERFETTO_PUBLIC_PERFETTO_C_H_
#define INCLUDE_PERFETTO_PUBLIC_PERFETTO_C_H_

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

#include "perfetto/public/abi/export.h"
#include "perfetto/public/compiler.h"
#include "perfetto/public/protozero_message.h"
#include "perfetto/public/stream_writer.h"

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

struct perfetto_data_source_state {
  PERFETTO_ATOMIC(PERFETTO_ATOMIC(bool) *) enabled;
  void* internal;
};

struct perfetto_data_source_tls_state {
  void* internal;
};

extern PERFETTO_SDK_EXPORT PERFETTO_ATOMIC(bool) perfetto_disabled;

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

struct PerfettoStreamWriter PERFETTO_SDK_EXPORT
perfetto_ds_new_packet(uint32_t i, void* ds_state, void* tls_inst);

void PERFETTO_SDK_EXPORT
perfetto_ds_finish_packet(uint32_t i,
                          void* ds_state,
                          void* tls_inst,
                          struct PerfettoStreamWriter*);

/* --- User friendly macros --- */

#define PERFETTO_DATA_SOURCE(NAME)                  \
  static struct perfetto_data_source_state NAME = { \
      ATOMIC_VAR_INIT(&perfetto_disabled), NULL};   \
  static thread_local struct perfetto_data_source_tls_state NAME##_tls_state

#define PERFETTO_DATA_SOURCE_REGISTER(NAME, str) \
  perfetto_ds_register(&(NAME), str)

struct perfetto_internal_iterator {
  uint32_t cached_instances;
  uint32_t next_i;
  void* ds_state;
  void* tls_inst;
};

struct perfetto_internal_iterator PERFETTO_SDK_EXPORT
perfetto_internal_iterator_initialize(
    struct perfetto_data_source_state* ds_state,
    struct perfetto_data_source_tls_state* tls_state);

void PERFETTO_SDK_EXPORT
perfetto_internal_iterate(struct perfetto_internal_iterator* iterator,
                          struct perfetto_data_source_state* ds_state,
                          struct perfetto_data_source_tls_state* tls_state);

static inline struct perfetto_internal_iterator
perfetto_internal_iterator_initialize_fastpath(
    struct perfetto_data_source_state* ds_state,
    struct perfetto_data_source_tls_state* tls_state) {
  // XXX is relaxed ok?
  PERFETTO_ATOMIC(bool)* enabled =
      atomic_load_explicit(&ds_state->enabled, memory_order_relaxed);
  if (PERFETTO_LIKELY(!atomic_load_explicit(enabled, memory_order_relaxed))) {
    struct perfetto_internal_iterator ret = {0, 0, NULL, NULL};
    return ret;
  }
  return perfetto_internal_iterator_initialize(ds_state, tls_state);
}

#define PERFETTO_DATA_SOURCE_TRACE(NAME, ITERATOR)                            \
  for (struct perfetto_internal_iterator ITERATOR =                           \
           perfetto_internal_iterator_initialize_fastpath(&(NAME),            \
                                                          &NAME##_tls_state); \
       (ITERATOR).tls_inst != NULL;                                           \
       perfetto_internal_iterate(&(ITERATOR), &(NAME), &NAME##_tls_state))

static inline void perfetto_ds_finish_message(
    struct perfetto_internal_iterator* iterator,
    struct protozero_message* msg) {
  protozero_message_finalize(msg);
  perfetto_ds_finish_packet(iterator->next_i, iterator->ds_state,
                            iterator->tls_inst, &msg->writer->writer);
}

static inline struct protozero_message_writer perfetto_data_source_new_packet(
    struct perfetto_internal_iterator* iterator) {
  struct protozero_message_writer ret;
  ret.writer = perfetto_ds_new_packet(iterator->next_i, iterator->ds_state,
                                      iterator->tls_inst);
  return ret;
}

static inline void perfetto_data_source_finish_packet(
    struct perfetto_internal_iterator* iterator,
    struct protozero_message* msg) {
  perfetto_ds_finish_message(iterator, msg);
}

struct protozero_heap_buffer {
  void* impl;
};

struct PerfettoStreamWriter PERFETTO_SDK_EXPORT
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
                             struct PerfettoStreamWriter*);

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

#endif  // INCLUDE_PERFETTO_PUBLIC_PERFETTO_C_H_
