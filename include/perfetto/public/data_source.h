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

#ifndef INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_
#define INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_

#include <threads.h>

#include "perfetto/public/abi/atomic.h"
#include "perfetto/public/abi/data_source_abi.h"
#include "perfetto/public/compiler.h"
#include "perfetto/public/protozero_message.h"

#ifdef __cplusplus
extern "C" {
#endif

struct perfetto_ds_type {
  PERFETTO_ATOMIC(PERFETTO_ATOMIC(bool) *) enabled;
  struct perfetto_ds_type_impl* impl;
};

struct perfetto_ds_type_tls {
  struct perfetto_ds_type_tls_impl* impl;
};

static inline bool perfetto_ds_type_register(struct perfetto_ds_type* ds_type,
                                             const char* data_source_name) {
  struct perfetto_ds_type_impl* ds_type_impl =
      perfetto_ds_type_impl_create(&ds_type->enabled, data_source_name);
  if (!ds_type_impl) {
    return false;
  }
  ds_type->impl = ds_type_impl;
  return true;
}

#define PERFETTO_DS_TYPE_DECLARE(NAME) \
  extern struct perfetto_ds_type NAME; \
  extern thread_local struct perfetto_ds_type_tls NAME##_tls_state

#define PERFETTO_DS_TYPE(NAME)                                             \
  PERFETTO_DS_TYPE_DECLARE(NAME);                                          \
  struct perfetto_ds_type NAME = {ATOMIC_VAR_INIT(&perfetto_atomic_false), \
                                  NULL};                                   \
  thread_local struct perfetto_ds_type_tls NAME##_tls_state

static inline struct perfetto_ds_tracer_iterator
perfetto_ds_type_trace_iterator_fastpath(
    struct perfetto_ds_type* ds_type,
    struct perfetto_ds_type_tls* ds_type_tls) {
  // XXX is relaxed ok?
  PERFETTO_ATOMIC(bool)* enabled =
      atomic_load_explicit(&ds_type->enabled, memory_order_relaxed);
  if (PERFETTO_LIKELY(!atomic_load_explicit(enabled, memory_order_relaxed))) {
    struct perfetto_ds_tracer_iterator ret = {0, PERFETTO_NULLPTR};
    return ret;
  }
  return perfetto_ds_type_impl_trace_iterate_start(ds_type->impl,
                                                   &ds_type_tls->impl);
}

#define PERFETTO_DATA_SOURCE_TRACE(NAME, ITERATOR)                          \
  for (struct perfetto_ds_tracer_iterator ITERATOR =                        \
           perfetto_ds_type_trace_iterator_fastpath(&(NAME),                \
                                                    &NAME##_tls_state);     \
       (ITERATOR).tracer != NULL; perfetto_ds_type_impl_trace_iterate_next( \
           (NAME).impl, NAME##_tls_state.impl, &(ITERATOR)))

// XXX Rename
static inline void perfetto_ds_finish_message(
    struct perfetto_ds_tracer_iterator* iterator,
    struct protozero_message* msg) {
  protozero_message_finalize(msg);
  perfetto_ds_tracer_impl_finish_packet(iterator->tracer, &msg->writer->writer);
}

// XXX Rename
static inline struct protozero_message_writer perfetto_data_source_new_packet(
    struct perfetto_ds_tracer_iterator* iterator) {
  struct protozero_message_writer ret;
  ret.writer = perfetto_ds_tracer_impl_new_packet(iterator->tracer);
  return ret;
}

// XXX Rename
static inline void perfetto_data_source_finish_packet(
    struct perfetto_ds_tracer_iterator* iterator,
    struct protozero_message* msg) {
  perfetto_ds_finish_message(iterator, msg);
}

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_DATA_SOURCE_H_
