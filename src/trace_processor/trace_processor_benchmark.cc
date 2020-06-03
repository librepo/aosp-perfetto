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

#include <random>

#include <benchmark/benchmark.h>

#include "perfetto/trace_processor/trace_processor.h"

namespace {

using perfetto::trace_processor::TraceProcessor;

static void BM_TraceProcessorNextAndColumn(benchmark::State& state) {
  constexpr uint32_t kRowCount = 1048576;

  auto tp = TraceProcessor::CreateInstance({});
  auto it = tp->ExecuteQuery("CREATE VIRTUAL TABLE win USING window");
  PERFETTO_CHECK(!it.Next());

  char update_sql[1024];
  snprintf(update_sql, sizeof(update_sql),
           "UPDATE win SET window_start = 0, window_dur = %u, quantum = 1",
           kRowCount);

  auto update_it = tp->ExecuteQuery(update_sql);
  PERFETTO_CHECK(!update_it.Next());

  uint32_t count = 0;
  for (auto _ : state) {
    if (count % kRowCount == 0) {
      state.PauseTiming();

      it = tp->ExecuteQuery("SELECT ts FROM win");
      count = 0;

      state.ResumeTiming();
    }

    benchmark::DoNotOptimize(it.Next());
    benchmark::DoNotOptimize(it.Get(0));

    count++;
  }
}
BENCHMARK(BM_TraceProcessorNextAndColumn);

static void BM_TraceProcessorSpanJoin(benchmark::State& state) {
  constexpr uint32_t kRowCount = 1048576;

  auto tp = TraceProcessor::CreateInstance({});
  auto it = tp->ExecuteQuery("CREATE VIRTUAL TABLE win_raw USING window");
  PERFETTO_CHECK(!it.Next());

  char update_sql[1024];
  snprintf(update_sql, sizeof(update_sql),
           "UPDATE win_raw SET window_start = 0, window_dur = %u, quantum = 1",
           kRowCount);
  auto update_it = tp->ExecuteQuery(update_sql);
  PERFETTO_CHECK(!update_it.Next());

  it = tp->ExecuteQuery("CREATE VIEW win AS SELECT ts, dur from win_raw");
  PERFETTO_CHECK(!it.Next());

  it = tp->ExecuteQuery("CREATE VIRTUAL TABLE sp USING span_join(win, win)");
  PERFETTO_CHECK(!it.Next());

  uint32_t count = 0;
  for (auto _ : state) {
    if (count % kRowCount == 0) {
      state.PauseTiming();

      it = tp->ExecuteQuery("SELECT ts FROM sp");
      count = 0;

      state.ResumeTiming();
    }

    benchmark::DoNotOptimize(it.Next());
    benchmark::DoNotOptimize(it.Get(0));

    count++;
  }
}
BENCHMARK(BM_TraceProcessorSpanJoin);

}  // namespace
