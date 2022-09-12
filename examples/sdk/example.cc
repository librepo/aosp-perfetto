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
#include <iostream>
#include <vector>

namespace {

void InitializePerfetto() {
  perfetto::TracingInitArgs args;
  // The backends determine where trace events are recorded. For this example we
  // are going to use the in-process tracing service, which only includes in-app
  // events.
  args.backends = perfetto::kInProcessBackend;

  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();
}

std::unique_ptr<perfetto::TracingSession> StartTracing() {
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
  return tracing_session;
}

void StopTracing(std::unique_ptr<perfetto::TracingSession> tracing_session) {
  // Make sure the last event is closed for this example.
  perfetto::TrackEvent::Flush();

  // Stop tracing and read the trace data.
  tracing_session->StopBlocking();
  std::vector<char> trace_data(tracing_session->ReadTraceBlocking());

  // Write the result into a file.
  // Note: To save memory with longer traces, you can tell Perfetto to write
  // directly into a file by passing a file descriptor into Setup() above.
  std::ofstream output;
  output.open("example.pftrace", std::ios::out | std::ios::binary);
  output.write(&trace_data[0], std::streamsize(trace_data.size()));
  output.close();
  PERFETTO_LOG(
      "Trace written in example.pftrace file. To read this trace in "
      "text form, run `./tools/traceconv text example.pftrace`");
}

uint64_t GetBootTimeNs() {
  return static_cast<uint64_t>(perfetto::base::GetBootTimeNs().count());
}

uint64_t WithInternedString() {
  constexpr size_t times = 1000000;
  auto t1 = GetBootTimeNs();
  for (size_t i = 0; i < times; i++)
    TRACE_EVENT_INSTANT("rendering", "EventName");
  auto t2 = GetBootTimeNs();
  return (t2 - t1 ) / times;
}

uint64_t WithoutInternedString() {
  constexpr size_t times = 1000000;
  std::vector<std::string> a(times);
  for (size_t i = 0; i < times; i++) {
    a[i] = "Event" + std::to_string(i);
  }
  auto t1 = GetBootTimeNs();
  for (size_t i = 0; i < times; i++) {
    TRACE_EVENT_INSTANT("rendering", perfetto::DynamicString{a[i].c_str()});
  }
  auto t2 = GetBootTimeNs();
  return (t2 - t1 ) / times;
}

}  // namespace

int main(int, const char**) {
  InitializePerfetto();
  auto tracing_session = StartTracing();
  std::cout << "CostOfInternedString = " << WithInternedString() << std::endl;
  std::cout << "CostOfNonInternedString = " << WithoutInternedString() << std::endl;
  StopTracing(std::move(tracing_session));
  return 0;
}
