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

void DrawPlayer(int player_number) {
  TRACE_EVENT("rendering", "DrawPlayer", "player_number", player_number);
  // Sleep to simulate a long computation.
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
}

void DrawGame() {
  // This is an example of an unscoped slice, which begins and ends at specific
  // points (instead of at the end of the current block scope).
  TRACE_EVENT_BEGIN("rendering", "DrawGame");
  DrawPlayer(1);
  DrawPlayer(2);
  TRACE_EVENT_END("rendering");

  // Record the rendering framerate as a counter sample.
  TRACE_COUNTER("rendering", "Framerate", 120);
}

}  // namespace



#include <chrono>  // NOLINT

#pragma GCC diagnostic ignored "-Wmissing-variable-declarations"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wglobal-constructors"


static auto start = std::chrono::high_resolution_clock::now();

inline uint64_t GetEpochNanos() {
  // using namespace std::chrono;  // NOLINT
  // // auto epoch_time = system_clock::now().time_since_epoch();
  // auto epoch_time = std::chrono::high_resolution_clock::now();
  // return duration_cast<nanoseconds>(epoch_time - start).count();
  return static_cast<uint64_t>(perfetto::base::GetWallTimeNs().count());
}

static uint64_t OverheadPerMacro(uint repeat, const char* event_name) {
  uint64_t t1 = GetEpochNanos();
  for (uint i = 0; i < repeat; i++) {
    TRACE_EVENT_BEGIN("rendering", perfetto::StaticString{event_name});
  }
  uint64_t t2 = GetEpochNanos();
  return t2 - t1;
}

const char* g_buffer[900000];
int g_buffer_ptr = 0;

static uint64_t OverheadPerMacro2(uint repeat, const char* event_name) {
  uint64_t t1 = GetEpochNanos();
  for (uint i = 0; i < repeat; i++) {
    g_buffer[g_buffer_ptr++] = "rendering";
    g_buffer[g_buffer_ptr++] = event_name;
    g_buffer[g_buffer_ptr++] = (const char*)GetEpochNanos();
  }
  uint64_t t2 = GetEpochNanos();
  return t2 - t1;
}


int main(int, const char**) {
  InitializePerfetto();
  auto tracing_session = StartTracing();

  // Give a custom name for the traced process.
  perfetto::ProcessTrack process_track = perfetto::ProcessTrack::Current();
  perfetto::protos::gen::TrackDescriptor desc = process_track.Serialize();
  desc.mutable_process()->set_process_name("Example");
  perfetto::TrackEvent::SetTrackDescriptor(process_track, desc);

  // Simulate some work that emits trace events.
  DrawGame();

  std::vector<std::string> v(13);  
  for (uint i = 0; i < 13; i++) {
    v[i] = "Event" + std::to_string(i);
  }

  for (uint i = 0; i < 13; i++) {
    g_buffer_ptr = 0;
    uint repeat = i < 3 ? (i+1u) : (i-2u)*10000;
    std::cout << "repeat = " << repeat << ", time = ";
    std::cout << OverheadPerMacro(repeat, v[i].c_str()) / repeat << std::endl;
  }

  StopTracing(std::move(tracing_session));
  return 0;
}
