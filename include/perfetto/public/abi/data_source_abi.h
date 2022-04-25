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

#ifndef INCLUDE_PERFETTO_PUBLIC_ABI_DATA_SOURCE_ABI_H_
#define INCLUDE_PERFETTO_PUBLIC_ABI_DATA_SOURCE_ABI_H_

#include <stdbool.h>

#include "perfetto/public/abi/atomic.h"
#include "perfetto/public/abi/export.h"
#include "perfetto/public/abi/stream_writer_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

// Opaque pointer to the internal representation of a data source type.
struct perfetto_ds_type_impl;

// Opaque pointer to the internal thread local state of a data source type.
struct perfetto_ds_type_tls_impl;

// Opaque pointer to the internal thread local state of a data source instance
// used for tracing.
struct perfetto_ds_tracer_impl;

// A global atomic boolean that's always false.
extern PERFETTO_SDK_EXPORT PERFETTO_ATOMIC(bool) perfetto_atomic_false;

// Creates a data source type called `data_source_type_name`.
//
// `**enabled_ptr` will be set to true when the data source type has been
// enabled.
//
// XXX I should take the whole data source type description, not just the name.
struct perfetto_ds_type_impl* PERFETTO_SDK_EXPORT perfetto_ds_type_impl_create(
    PERFETTO_ATOMIC(PERFETTO_ATOMIC(bool) *) * enabled_ptr,
    const char* data_source_type_name);

// XXX Rename
struct perfetto_ds_tracer_iterator {
  uint32_t inst_id;
  struct perfetto_ds_tracer_impl* tracer;
};

// XXX Comment
struct perfetto_ds_tracer_iterator PERFETTO_SDK_EXPORT
perfetto_ds_type_impl_trace_iterate_start(struct perfetto_ds_type_impl*,
                                          struct perfetto_ds_type_tls_impl**);

// XXX Comment
void PERFETTO_SDK_EXPORT
perfetto_ds_type_impl_trace_iterate_next(struct perfetto_ds_type_impl*,
                                         struct perfetto_ds_type_tls_impl*,
                                         struct perfetto_ds_tracer_iterator*);

// XXX Comment
struct PerfettoStreamWriter PERFETTO_SDK_EXPORT
perfetto_ds_tracer_impl_new_packet(struct perfetto_ds_tracer_impl* tls_inst);

// XXX Comment
void PERFETTO_SDK_EXPORT
perfetto_ds_tracer_impl_finish_packet(struct perfetto_ds_tracer_impl* tls_inst,
                                      struct PerfettoStreamWriter*);

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_ABI_DATA_SOURCE_ABI_H_
