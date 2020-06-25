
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

#include "src/trace_processor/rpc/query_result_serializer.h"

#include <benchmark/benchmark.h>

#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "protos/perfetto/trace_processor/trace_processor.pbzero.h"

using perfetto::trace_processor::Config;
using perfetto::trace_processor::TraceProcessor;
using perfetto::trace_processor::QueryResultSerializer;
using VectorType = perfetto::base::ByteVector;

static PERFETTO_NO_INLINE void Consume(const uint8_t* data, size_t size) {
  uint8_t hash = 0;
  for (size_t i = 0; i < size; i++)
    hash += data[i];
  PERFETTO_CHECK(hash != 42 || size != 42);
}

static void RunQueryChecked(TraceProcessor* tp, const std::string& query) {
  auto iter = tp->ExecuteQuery(query);
  iter.Next();
  PERFETTO_CHECK(iter.Status().ok());
}

static void BM_QueryResultSerializer_Mixed(benchmark::State& state) {
  auto tp = TraceProcessor::CreateInstance(Config());
  RunQueryChecked(tp.get(), "create virtual table win using window;");
  RunQueryChecked(tp.get(),
                  "update win set window_start=0, window_dur=50000, quantum=1 "
                  "where rowid = 0");
  // ser.set_batch_size_for_testing(16, 4096);
  VectorType buf;
  for (auto _ : state) {
    auto iter = tp->ExecuteQuery(
        "select dur || dur as x, ts, dur * 1.0 as dur, quantum_ts from win");
    QueryResultSerializer serializer(std::move(iter));
    while (serializer.Serialize(&buf))
      buf.clear();
  }
  Consume(buf.data(), buf.size());
  benchmark::ClobberMemory();
}


static void BM_QueryResultSerializer_Strings(benchmark::State& state) {
  auto tp = TraceProcessor::CreateInstance(Config());
  RunQueryChecked(tp.get(), "create virtual table win using window;");
  RunQueryChecked(tp.get(),
                  "update win set window_start=0, window_dur=10000, quantum=1 "
                  "where rowid = 0");
  // ser.set_batch_size_for_testing(16, 4096);
  VectorType buf;
  for (auto _ : state) {
    auto iter = tp->ExecuteQuery(
        "select  ts || '-' || ts , (dur * 1.0) || dur from win");
    QueryResultSerializer serializer(std::move(iter));
    while (serializer.Serialize(&buf))
      buf.clear();
  }
  Consume(buf.data(), buf.size());
  benchmark::DoNotOptimize(buf.data());
  benchmark::ClobberMemory();
}

BENCHMARK(BM_QueryResultSerializer_Mixed);
BENCHMARK(BM_QueryResultSerializer_Strings);
