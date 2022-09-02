/*
 * Copyright (C) 2020 The Android Open Source Project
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

// This example demonstrates in-process tracing with Perfetto.
// This program adds trace in a few example functions like DrawPlayer DrawGame
// etc. and collect the trace in file `example.pftrace`.
// This output file is not readable directly. It can be read after converting
// it to text, by running the command:
// `./tools/traceconv text example.pftrace`
// or it can be opened in UI : https://ui.perfetto.dev
//
// To compile this file, run: `./tools/ninja -C out/default sdk_example`.

#include "trace_categories.h"

#include <chrono>
#include <fstream>
#include <thread>

namespace {

void InitializePerfetto() {
  perfetto::TracingInitArgs args;
  // The backends determine where trace events are recorded. For this example we
  // are going to use the in-process tracing service, which only includes in-app
  // events.
  args.backends = perfetto::kInProcessBackend;
  args.disallow_concurrent_sessions = true;

  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();
}

std::unique_ptr<perfetto::TracingSession> StartTracing() {
  PERFETTO_LOG("-------------StartTracing");
  // The trace config defines which types of data sources are enabled for
  // recording. In this example we just need the "track_event" data source,
  // which corresponds to the TRACE_EVENT trace points.
  perfetto::TraceConfig cfg;
  cfg.add_buffers()->set_size_kb(1024);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");

  auto tracing_session = perfetto::Tracing::NewTrace();
  tracing_session->Setup(cfg);
  tracing_session->StartBlocking();
  PERFETTO_LOG("@@@@@@@@@@@@@@----StartTracing");
  return tracing_session;
}

void StopTracing(const char* fn,
                 std::unique_ptr<perfetto::TracingSession> tracing_session) {
  PERFETTO_LOG("-----------StopTracing");

  // Make sure the last event is closed for this example.
  perfetto::TrackEvent::Flush();

  // Stop tracing and read the trace data.
  tracing_session->StopBlocking();
  PERFETTO_LOG("tracing_session->StopBlocking");
  std::vector<char> trace_data(tracing_session->ReadTraceBlocking());
  PERFETTO_LOG("trace_data of %zu bytes", trace_data.size());

  // Write the result into a file.
  // Note: To save memory with longer traces, you can tell Perfetto to write
  // directly into a file by passing a file descriptor into Setup() above.
  std::ofstream output;
  output.open(fn, std::ios::out | std::ios::binary);
  output.write(&trace_data[0], std::streamsize(trace_data.size()));
  output.close();
  PERFETTO_LOG(
      "Trace written in example.pftrace file. To read this trace in "
      "text form, run `./tools/traceconv text example.pftrace`");
  PERFETTO_LOG("xxxxxxxxxxxx-------StopTracing");
}

}  // namespace

int main(int, const char**) {
  InitializePerfetto();
  auto tracing_session1 = StartTracing();

  // Simulate some work that emits trace events.
  TRACE_EVENT_BEGIN("rendering", "DrawGame1");
  auto tracing_session2 = StartTracing();
  TRACE_EVENT_BEGIN("rendering", "DrawGame2");
  StopTracing("example1.pftrace", std::move(tracing_session1));
  StopTracing("example2.pftrace", std::move(tracing_session2));
  auto tracing_session3 = StartTracing();
  TRACE_EVENT_BEGIN("rendering", "DrawGame3");
  StopTracing("example3.pftrace", std::move(tracing_session3));

  return 0;
}
