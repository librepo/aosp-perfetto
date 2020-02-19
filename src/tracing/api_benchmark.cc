// Copyright (C) 2020 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <benchmark/benchmark.h>

#include "perfetto/tracing.h"
#include "protos/perfetto/trace/test_event.pbzero.h"
#include "protos/perfetto/trace/track_event/log_message.pbzero.h"

PERFETTO_DEFINE_CATEGORIES(perfetto::Category("benchmark"));
PERFETTO_TRACK_EVENT_STATIC_STORAGE();

namespace {

static constexpr char kDataSourceName[] = "benchmark";

class BenchmarkDataSource : public perfetto::DataSource<BenchmarkDataSource> {
 public:
  void OnSetup(const SetupArgs&) override {}
  void OnStart(const StartArgs&) override {}
  void OnStop(const StopArgs&) override {}
};

static void BM_TracingDataSourceDisabled(benchmark::State& state) {
  while (state.KeepRunning()) {
    BenchmarkDataSource::Trace([&](BenchmarkDataSource::TraceContext) {});
  }
}

static void BM_TracingDataSourceLambda(benchmark::State& state) {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kInProcessBackend;
  perfetto::Tracing::Initialize(args);

  perfetto::DataSourceDescriptor dsd;
  dsd.set_name(kDataSourceName);
  BenchmarkDataSource::Register(dsd);

  perfetto::TraceConfig cfg;
  cfg.add_buffers()->set_size_kb(1024);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name(std::string(kDataSourceName));
  auto tracing_session =
      perfetto::Tracing::NewTrace(perfetto::kInProcessBackend);
  tracing_session->Setup(cfg);
  tracing_session->StartBlocking();

  while (state.KeepRunning()) {
    BenchmarkDataSource::Trace([&](BenchmarkDataSource::TraceContext ctx) {
      auto packet = ctx.NewTracePacket();
      packet->set_timestamp(42);
      packet->set_for_testing()->set_str("benchmark");
    });
  }

  tracing_session->StopBlocking();
  PERFETTO_CHECK(!tracing_session->ReadTraceBlocking().empty());
}

static void BM_TracingTrackEventDisabled(benchmark::State& state) {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kInProcessBackend;
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();

  while (state.KeepRunning()) {
    TRACE_EVENT_BEGIN("benchmark", "DisabledEvent");
  }
}

static void BM_TracingTrackEventBasic(benchmark::State& state) {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kInProcessBackend;
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();

  perfetto::TraceConfig cfg;
  cfg.add_buffers()->set_size_kb(1024);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");
  auto tracing_session =
      perfetto::Tracing::NewTrace(perfetto::kInProcessBackend);
  tracing_session->Setup(cfg);
  tracing_session->StartBlocking();

  while (state.KeepRunning()) {
    TRACE_EVENT_BEGIN("benchmark", "Event");
  }

  tracing_session->StopBlocking();
  PERFETTO_CHECK(!tracing_session->ReadTraceBlocking().empty());
}

static void BM_TracingTrackEventDebugAnnotations(benchmark::State& state) {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kInProcessBackend;
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();

  perfetto::TraceConfig cfg;
  cfg.add_buffers()->set_size_kb(1024);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");
  auto tracing_session =
      perfetto::Tracing::NewTrace(perfetto::kInProcessBackend);
  tracing_session->Setup(cfg);
  tracing_session->StartBlocking();

  while (state.KeepRunning()) {
    TRACE_EVENT_BEGIN("benchmark", "Event", "value", 42);
  }

  tracing_session->StopBlocking();
  PERFETTO_CHECK(!tracing_session->ReadTraceBlocking().empty());
}

static void BM_TracingTrackEventLambda(benchmark::State& state) {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kInProcessBackend;
  perfetto::Tracing::Initialize(args);
  perfetto::TrackEvent::Register();

  perfetto::TraceConfig cfg;
  cfg.add_buffers()->set_size_kb(1024);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");
  auto tracing_session =
      perfetto::Tracing::NewTrace(perfetto::kInProcessBackend);
  tracing_session->Setup(cfg);
  tracing_session->StartBlocking();

  while (state.KeepRunning()) {
    TRACE_EVENT_BEGIN("benchmark", "Event", [&](perfetto::EventContext ctx) {
      auto* log = ctx.event()->set_log_message();
      log->set_source_location_iid(42);
      log->set_body_iid(1234);
    });
  }

  tracing_session->StopBlocking();
  PERFETTO_CHECK(!tracing_session->ReadTraceBlocking().empty());
}

}  // namespace

BENCHMARK(BM_TracingDataSourceDisabled);
BENCHMARK(BM_TracingDataSourceLambda);
BENCHMARK(BM_TracingTrackEventBasic);
BENCHMARK(BM_TracingTrackEventDebugAnnotations);
BENCHMARK(BM_TracingTrackEventDisabled);
BENCHMARK(BM_TracingTrackEventLambda);
