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

#include "perfetto/public/abi/tracing_session_abi.h"

#include "perfetto/tracing/backend_type.h"
#include "perfetto/tracing/tracing.h"
#include "protos/perfetto/config/trace_config.gen.h"

struct perfetto_tracing_session_impl* perfetto_tracing_session_impl_create(
    PerfettoBackendTypes backend) {
  uint32_t backend_type = 0;
  if (backend & PERFETTO_BACKEND_IN_PROCESS) {
    backend_type |= perfetto::kInProcessBackend;
  }
  if (backend & PERFETTO_BACKEND_SYSTEM) {
    backend_type |= perfetto::kSystemBackend;
  }
  auto tracing_session = perfetto::Tracing::NewTrace(
      static_cast<perfetto::BackendType>(backend_type));
  // XXX static assert that tracing_session unique_ptr uses a default deleter.
  return reinterpret_cast<struct perfetto_tracing_session_impl*>(
      tracing_session.release());
}

void perfetto_tracing_session_impl_setup(
    struct perfetto_tracing_session_impl* session,
    void* cfg_begin,
    size_t cfg_len) {
  auto* ts = reinterpret_cast<perfetto::TracingSession*>(session);
  perfetto::TraceConfig cfg;
  cfg.ParseFromArray(cfg_begin, cfg_len);
  ts->Setup(cfg);
}

void perfetto_tracing_session_impl_start(
    struct perfetto_tracing_session_impl* session) {
  auto* ts = reinterpret_cast<perfetto::TracingSession*>(session);
  ts->Start();
}

void perfetto_tracing_session_impl_start_blocking(
    struct perfetto_tracing_session_impl* session) {
  auto* ts = reinterpret_cast<perfetto::TracingSession*>(session);
  ts->StartBlocking();
}

void perfetto_tracing_session_impl_stop(
    struct perfetto_tracing_session_impl* session) {
  auto* ts = reinterpret_cast<perfetto::TracingSession*>(session);
  ts->Stop();
}

void perfetto_tracing_session_impl_stop_blocking(
    struct perfetto_tracing_session_impl* session) {
  auto* ts = reinterpret_cast<perfetto::TracingSession*>(session);
  ts->StopBlocking();
}

struct protozero_owned_buffer perfetto_tracing_session_impl_read_trace_blocking(
    struct perfetto_tracing_session_impl* session) {
  auto* ts = reinterpret_cast<perfetto::TracingSession*>(session);
  std::vector<char> data = ts->ReadTraceBlocking();
  // XXX slow and inefficient.
  void* ret = malloc(data.size());
  memcpy(ret, data.data(), data.size());
  return {ret, data.size()};
}

void perfetto_tracing_session_impl_delete(
    struct perfetto_tracing_session_impl* session) {
  auto* ts = reinterpret_cast<perfetto::TracingSession*>(session);
  delete ts;
}
