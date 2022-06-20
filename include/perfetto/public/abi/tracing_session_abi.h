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

#ifndef INCLUDE_PERFETTO_PUBLIC_ABI_TRACING_SESSION_ABI_H_
#define INCLUDE_PERFETTO_PUBLIC_ABI_TRACING_SESSION_ABI_H_

#include <stddef.h>
#include <stdint.h>

#include "perfetto/public/abi/backend_type.h"
#include "perfetto/public/abi/export.h"

#ifdef __cplusplus
extern "C" {
#endif

struct protozero_owned_buffer {
  // must be manually freed. XXX ugly.
  void* data;
  size_t size;
};

// Opaque pointer to the internal representation of a tracing session.
struct perfetto_tracing_session_impl;

PERFETTO_SDK_EXPORT struct perfetto_tracing_session_impl*
perfetto_tracing_session_impl_create(PerfettoBackendTypes backend);

PERFETTO_SDK_EXPORT void perfetto_tracing_session_impl_setup(
    struct perfetto_tracing_session_impl*,
    void* cfg_begin,
    size_t cfg_len);

PERFETTO_SDK_EXPORT void perfetto_tracing_session_impl_start(
    struct perfetto_tracing_session_impl*);

PERFETTO_SDK_EXPORT void perfetto_tracing_session_impl_start_blocking(
    struct perfetto_tracing_session_impl*);

PERFETTO_SDK_EXPORT void perfetto_tracing_session_impl_stop(
    struct perfetto_tracing_session_impl*);

PERFETTO_SDK_EXPORT void perfetto_tracing_session_impl_stop_blocking(
    struct perfetto_tracing_session_impl*);

PERFETTO_SDK_EXPORT struct protozero_owned_buffer
perfetto_tracing_session_impl_read_trace_blocking(
    struct perfetto_tracing_session_impl*);

PERFETTO_SDK_EXPORT void perfetto_tracing_session_impl_delete(
    struct perfetto_tracing_session_impl*);

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_ABI_TRACING_SESSION_ABI_H_
