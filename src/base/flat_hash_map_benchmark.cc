// Copyright (C) 2019 The Android Open Source Project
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

#include <functional>
#include <random>
#include <unordered_map>

#include <benchmark/benchmark.h>
#include <sys/mman.h>
#include <unistd.h>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/hash.h"
#include "perfetto/ext/base/string_view.h"

#include "src/base/test/robin_map.h"

namespace {

using namespace perfetto;
using ::benchmark::Counter;

struct TraceStrings {
  explicit TraceStrings(size_t limit = std::numeric_limits<size_t>::max())
      : limit_(limit) {
    auto f = base::OpenFile("/s/trace_strings", O_RDONLY);
    auto sz = static_cast<size_t>(lseek(*f, 0, SEEK_END));
    void* ptr = mmap(nullptr, sz, PROT_READ, MAP_PRIVATE, *f, 0);
    madvise(ptr, sz, MADV_WILLNEED);
    PERFETTO_CHECK(ptr != MAP_FAILED);
    all_strings_ = base::StringView(static_cast<char*>(ptr), sz);
    cur_buf_ = all_strings_;
  }

  void Reset() {
    cur_buf_ = all_strings_;
    num_strings = 0;
  }

  bool Next() {
    if (num_strings >= limit_)
      return false;

    auto next = cur_buf_.find('\n');
    if (next == base::StringView::npos)
      return false;

    cur_line = cur_buf_.substr(0, next);
    cur_buf_ = cur_buf_.substr(next + 1);
    num_strings++;
    if (!skip_hash) {
      base::Hash hasher;
      hasher.Update(cur_line.data(), cur_line.size());
      cur_hash = hasher.digest();
    }
    return true;
  }

  bool skip_hash = false;
  base::StringView all_strings_;
  base::StringView cur_buf_;
  base::StringView cur_line;
  uint64_t cur_hash = 0;
  size_t num_strings = 0;
  size_t limit_;
};

std::vector<int> GetRandData(int num_values, double dupe_probability = 0.9) {
  PERFETTO_CHECK(dupe_probability >= 0.0);
  PERFETTO_CHECK(dupe_probability <= 1.0);
  std::vector<int> rnd_data;
  std::minstd_rand0 rng(0);
  int max_val = static_cast<int>(num_values * (1.0 - dupe_probability));
  std::uniform_int_distribution<> distrib(0, max_val);
  for (int i = 0; i < num_values; i++)
    rnd_data.push_back(static_cast<int>(distrib(rng)));
  return rnd_data;
}

bool IsBenchmarkFunctionalOnly() {
  return getenv("BENCHMARK_FUNCTIONAL_TEST_ONLY") != nullptr;
}

void BenchmarkArgs(benchmark::internal::Benchmark* b) {
  if (IsBenchmarkFunctionalOnly()) {
    b->Arg(64);
  } else {
    // b->RangeMultiplier(2)->Range(64, 4096);
    b->Arg(10 * 1000 * 1000);
  }
}

void BM_FlatHashMapTraceStringsInsert(benchmark::State& state) {
  TraceStrings trace_strings;

  for (auto _ : state) {
    trace_strings.Reset();
    base::FlatHashMap<uint64_t, int, base::AlreadyHashed<uint64_t>> fmap;
    while (trace_strings.Next())
      fmap.Insert(trace_strings.cur_hash, 42);

    benchmark::ClobberMemory();
    state.counters["uniq"] = Counter(static_cast<double>(fmap.size()));
    state.counters["tot"] =
        Counter(static_cast<double>(trace_strings.num_strings));
    state.counters["rate"] =
        Counter(static_cast<double>(trace_strings.num_strings),
                Counter::kIsIterationInvariantRate);
  }
}

void BM_UnorderedMapTraceStringsInsert(benchmark::State& state) {
  TraceStrings trace_strings;

  for (auto _ : state) {
    trace_strings.Reset();
    std::unordered_map<uint64_t, int, base::AlreadyHashed<uint64_t>> umap;
    while (trace_strings.Next())
      umap.insert({trace_strings.cur_hash, 42});

    benchmark::ClobberMemory();
    state.counters["uniq"] = Counter(static_cast<double>(umap.size()));
    state.counters["tot"] =
        Counter(static_cast<double>(trace_strings.num_strings));
    state.counters["rate"] =
        Counter(static_cast<double>(trace_strings.num_strings),
                Counter::kIsIterationInvariantRate);
  }
}

void BM_RobinMapTraceStringsInsert(benchmark::State& state) {
  TraceStrings trace_strings;

  for (auto _ : state) {
    trace_strings.Reset();
    tsl::robin_map<uint64_t, int, base::AlreadyHashed<uint64_t>> rmap;
    while (trace_strings.Next())
      rmap.insert({trace_strings.cur_hash, 42});

    benchmark::ClobberMemory();
    state.counters["uniq"] = Counter(static_cast<double>(rmap.size()));
    state.counters["tot"] =
        Counter(static_cast<double>(trace_strings.num_strings));
    state.counters["rate"] =
        Counter(static_cast<double>(trace_strings.num_strings),
                Counter::kIsIterationInvariantRate);
  }
}

void BM_FlatHashMapInsert(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(static_cast<int>(state.range(0)));
  for (auto _ : state) {
    perfetto::base::FlatHashMap<int, int> fmap;
    for (const int val : rnd_data)
      fmap.Insert(val, val);
    benchmark::DoNotOptimize(fmap);
    benchmark::ClobberMemory();
  }
  state.counters["insertions"] = Counter(static_cast<double>(rnd_data.size()),
                                         Counter::kIsIterationInvariantRate);
}

void BM_UnorderedMapInsert(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(static_cast<int>(state.range(0)));
  for (auto _ : state) {
    std::unordered_map<int, int> umap;
    for (const int val : rnd_data)
      umap.insert({val, val});
    benchmark::DoNotOptimize(umap);
    benchmark::ClobberMemory();
  }
  state.counters["insertions"] = Counter(static_cast<double>(rnd_data.size()),
                                         Counter::kIsIterationInvariantRate);
}

void BM_RobinMapInsert(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(static_cast<int>(state.range(0)));
  for (auto _ : state) {
    tsl::robin_map<int, int> rmap;
    for (const int val : rnd_data)
      rmap.insert({val, val});
    benchmark::DoNotOptimize(rmap);
    benchmark::ClobberMemory();
  }
  state.counters["insertions"] = Counter(static_cast<double>(rnd_data.size()),
                                         Counter::kIsIterationInvariantRate);
}

void BM_FlatHashMapLookup(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(static_cast<int>(state.range(0)));
  perfetto::base::FlatHashMap<int, int> fmap;
  for (const int val : rnd_data)
    fmap.Insert(val, val);
  for (auto _ : state) {
    int total = 0;
    for (const int val : rnd_data)
      total += *fmap.Find(val);
    benchmark::DoNotOptimize(total);
    benchmark::ClobberMemory();
  }
  state.counters["lookups"] = Counter(static_cast<double>(rnd_data.size()),
                                      Counter::kIsIterationInvariantRate);
}

void BM_FlatHashMapLookupIter(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(static_cast<int>(state.range(0)));
  perfetto::base::FlatHashMap<int, int> fmap;
  for (const int val : rnd_data)
    fmap.Insert(val, val);

  for (auto _ : state) {
    int total = 0;
    for (const int val : rnd_data)
      total += *fmap.Find(val);
    benchmark::DoNotOptimize(total);
    benchmark::ClobberMemory();
  }
  state.counters["lookups"] = Counter(static_cast<double>(rnd_data.size()),
                                      Counter::kIsIterationInvariantRate);
}

void BM_UnorderedMapLookup(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(static_cast<int>(state.range(0)));
  std::unordered_map<int, int> umap;
  for (const int val : rnd_data)
    umap.insert({val, val});
  for (auto _ : state) {
    for (const int val : rnd_data) {
      auto it = umap.find(val);
      benchmark::DoNotOptimize(it);
    }
    benchmark::ClobberMemory();
  }
  state.counters["lookups"] = Counter(static_cast<double>(rnd_data.size()),
                                      Counter::kIsIterationInvariantRate);
}

void BM_RobinMapLookup(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(static_cast<int>(state.range(0)));
  tsl::robin_map<int, int> rmap;
  for (const int val : rnd_data)
    rmap.insert({val, val});
  for (auto _ : state) {
    for (const int val : rnd_data) {
      auto it = rmap.find(val);
      benchmark::DoNotOptimize(it);
    }
    benchmark::ClobberMemory();
  }
  state.counters["lookups"] = Counter(static_cast<double>(rnd_data.size()),
                                      Counter::kIsIterationInvariantRate);
}
}  // namespace

BENCHMARK(BM_FlatHashMapTraceStringsInsert);
BENCHMARK(BM_UnorderedMapTraceStringsInsert);
BENCHMARK(BM_RobinMapTraceStringsInsert);

BENCHMARK(BM_FlatHashMapInsert)->Apply(BenchmarkArgs);
BENCHMARK(BM_RobinMapInsert)->Apply(BenchmarkArgs);
BENCHMARK(BM_UnorderedMapInsert)->Apply(BenchmarkArgs);

BENCHMARK(BM_FlatHashMapLookup)->Apply(BenchmarkArgs);
BENCHMARK(BM_FlatHashMapLookupIter)->Apply(BenchmarkArgs);
BENCHMARK(BM_RobinMapLookup)->Apply(BenchmarkArgs);
BENCHMARK(BM_UnorderedMapLookup)->Apply(BenchmarkArgs);
