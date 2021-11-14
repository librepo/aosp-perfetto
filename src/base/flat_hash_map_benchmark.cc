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

// This benchmark allows to compare our FlatHashMap implementation against
// reference implementations from Absl, Folly (FB), and Tssil's RobinHood map.
// Those libraries are not checked in into the repo. If you want to reproduce
// the benchmark you need to:
// - Manually install the three libraries using following the instructions in
//   their readme (they all use cmake).
// - When running cmake, remember to pass -DCMAKE_BUILD_TYPE=Release. That
//   enables -DNDEBUG -O3 which leads to a more fair comparison.
// - Set the GN var perfetto_benchmark_3p_libs_prefix="/usr/local" (or whatever
//   other directory you set as DESTDIR when running make install).
// The presence of the perfetto_benchmark_3p_libs_prefix GN variable will
// automatically define PERFETTO_HASH_MAP_COMPARE_THIRD_PARTY_LIBS.

#if defined(PERFETTO_HASH_MAP_COMPARE_THIRD_PARTY_LIBS)

// Last tested: https://github.com/abseil/abseil-cpp @ f2dbd918d.
#include <absl/container/flat_hash_map.h>

// Last tested: https://github.com/facebook/folly @ 028a9abae3.
#include <folly/container/F14Map.h>

// Last tested: https://github.com/Tessil/robin-map @ a603419b9.
#include <tsl/robin_map.h>
#endif

namespace {

using namespace perfetto;
using ::benchmark::Counter;

// Our FlatHashMap doesn't have a STL-like interface, mainly because we use
// columnar-oriented storage, not array-of-tuples, so we can't easily map into
// that interface. This wrapper makes our FlatHashMap compatible with STL (just
// for what it takes to build this translation unit), at the cost of some small
// performance penalty (around 1-2%).
template <typename Key, typename Value, typename Hasher, typename Probe>
class FlatHashMapWrapper : public base::FlatHashMap<Key, Value, Hasher, Probe> {
 public:
  struct Iterator {
    using value_type = std::pair<const Key&, Value&>;
    Iterator(const Key& k, Value& v) : pair_{k, v} {}
    value_type* operator->() { return &pair_; }
    value_type& operator*() { return pair_; }
    bool operator==(const Iterator& other) const {
      return &pair_.first == &other.pair_.first;
    }
    bool operator!=(const Iterator& other) const { return !operator==(other); }
    value_type pair_;
  };

  void insert(std::pair<Key, Value>&& pair) {
    this->Insert(std::move(pair.first), std::move(pair.second));
  }

  Iterator find(const Key& key) {
    const size_t idx = this->FindInternal(key);
    return Iterator(*this->get_key(idx), *this->get_value(idx));
  }

  Iterator end() {
    return Iterator(*this->get_key(this->kNotFound),
                    *this->get_value(this->kNotFound));
  }
};

struct TraceStrings {
  explicit TraceStrings(size_t limit = std::numeric_limits<size_t>::max())
      : limit_(limit) {
    // This requires that the user has downloaded the file
    // go/perfetto-benchmark-trace-strings into /tmp/trace_strings. The file is
    // too big (2.3 GB after uncompression) and it's not worth adding it to the
    // CI / //test/data (also contains data that cannot be fully public).
    auto f = base::OpenFile("/tmp/trace_strings", O_RDONLY);
    if (!f)
      return;  // The benchmark below will print an error.
    auto sz = static_cast<size_t>(lseek(*f, 0, SEEK_END));
    void* ptr = mmap(nullptr, sz, PROT_READ, MAP_PRIVATE, *f, 0);
    madvise(ptr, sz, MADV_WILLNEED);
    PERFETTO_CHECK(ptr != MAP_FAILED);
    all_strings_ = base::StringView(static_cast<char*>(ptr), sz);
    cur_buf_ = all_strings_;
    loaded = true;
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

  bool loaded = false;
  bool skip_hash = false;
  base::StringView all_strings_;
  base::StringView cur_buf_;
  base::StringView cur_line;
  uint64_t cur_hash = 0;
  size_t num_strings = 0;
  size_t limit_;
};

bool IsBenchmarkFunctionalOnly() {
  return getenv("BENCHMARK_FUNCTIONAL_TEST_ONLY") != nullptr;
}

std::vector<int> GetRandData(double collision_prob = 0) {
  const int num_values = IsBenchmarkFunctionalOnly() ? 100 : 10 * 1000 * 1000;
  PERFETTO_CHECK(collision_prob >= 0.0 && collision_prob <= 1.0);
  std::vector<int> rnd_data;
  std::minstd_rand0 rng(0);
  int max_val = static_cast<int>(num_values * (1.0 - collision_prob));
  std::uniform_int_distribution<> distrib(0, max_val);
  for (int i = 0; i < num_values; i++)
    rnd_data.push_back(static_cast<int>(distrib(rng)));
  return rnd_data;
}

template <typename MapType>
void BM_FlatHashMap_InsertTraceStrings(benchmark::State& state) {
  TraceStrings trace_strings;
  if (!trace_strings.loaded) {
    state.SkipWithError(
        "Test strings missing. Googlers: download "
        "go/perfetto-benchmark-trace-strings and save into /tmp/trace_strings");
    return;
  }
  for (auto _ : state) {
    trace_strings.Reset();
    MapType mapz;
    while (trace_strings.Next())
      mapz.insert({trace_strings.cur_hash, 42});

    benchmark::ClobberMemory();
    state.counters["uniq"] = Counter(static_cast<double>(mapz.size()));
  }
  state.counters["tot"] =
      Counter(static_cast<double>(trace_strings.num_strings),
              Counter::kIsIterationInvariant);
  state.counters["rate"] =
      Counter(static_cast<double>(trace_strings.num_strings),
              Counter::kIsIterationInvariantRate);
}

template <typename MapType>
void BM_FlatHashMap_InsertRandInts(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData();
  for (auto _ : state) {
    MapType mapz;
    for (const int val : rnd_data)
      mapz.insert({val, val});
    benchmark::DoNotOptimize(mapz);
    benchmark::ClobberMemory();
  }
  state.counters["insertions"] = Counter(static_cast<double>(rnd_data.size()),
                                         Counter::kIsIterationInvariantRate);
}

template <typename MapType>
void BM_FlatHashMap_InsertCollidingRandInts(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData(/*collision_prob=*/0.9);
  for (auto _ : state) {
    MapType mapz;
    for (const int val : rnd_data)
      mapz.insert({val, val});
    benchmark::DoNotOptimize(mapz);
    benchmark::ClobberMemory();
  }
  state.counters["insertions"] = Counter(static_cast<double>(rnd_data.size()),
                                         Counter::kIsIterationInvariantRate);
}

template <typename MapType>
void BM_FlatHashMap_LookupRandInts(benchmark::State& state) {
  std::vector<int> rnd_data = GetRandData();
  MapType mapz;
  for (const int val : rnd_data)
    mapz.insert({val, val});

  for (auto _ : state) {
    int64_t total = 0;
    for (const int val : rnd_data) {
      auto it = mapz.find(static_cast<uint64_t>(val));
      PERFETTO_CHECK(it != mapz.end());
      total += it->second;
    }
    benchmark::DoNotOptimize(total);
    benchmark::ClobberMemory();
    state.counters["sum"] = Counter(static_cast<double>(total));
  }
  state.counters["lookups"] = Counter(static_cast<double>(rnd_data.size()),
                                      Counter::kIsIterationInvariantRate);
}

}  // namespace

using PerfettoMap_LinearProbing =
    FlatHashMapWrapper<uint64_t,
                       int,
                       base::AlreadyHashed<uint64_t>,
                       base::LinearProbe>;
using PerfettoMap_QuadraticProbing =
    FlatHashMapWrapper<uint64_t,
                       int,
                       base::AlreadyHashed<uint64_t>,
                       base::QuadraticProbe>;
using StdUnorderedMap =
    std::unordered_map<uint64_t, int, base::AlreadyHashed<uint64_t>>;

#if defined(PERFETTO_HASH_MAP_COMPARE_THIRD_PARTY_LIBS)
using RobinMap = tsl::robin_map<uint64_t, int, base::AlreadyHashed<uint64_t>>;
using AbslFlatHashMap =
    absl::flat_hash_map<uint64_t, int, base::AlreadyHashed<uint64_t>>;
using FollyF14FastMap =
    folly::F14FastMap<uint64_t, int, base::AlreadyHashed<uint64_t>>;
#endif

BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertTraceStrings,
                   PerfettoMap_LinearProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertTraceStrings,
                   PerfettoMap_QuadraticProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertTraceStrings, StdUnorderedMap);
#if defined(PERFETTO_HASH_MAP_COMPARE_THIRD_PARTY_LIBS)
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertTraceStrings, RobinMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertTraceStrings, AbslFlatHashMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertTraceStrings, FollyF14FastMap);
#endif

BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertRandInts, PerfettoMap_LinearProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertRandInts, PerfettoMap_QuadraticProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertRandInts, StdUnorderedMap);
#if defined(PERFETTO_HASH_MAP_COMPARE_THIRD_PARTY_LIBS)
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertRandInts, RobinMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertRandInts, AbslFlatHashMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertRandInts, FollyF14FastMap);
#endif

BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertCollidingRandInts,
                   PerfettoMap_LinearProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertCollidingRandInts,
                   PerfettoMap_QuadraticProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertCollidingRandInts, StdUnorderedMap);
#if defined(PERFETTO_HASH_MAP_COMPARE_THIRD_PARTY_LIBS)
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertCollidingRandInts, RobinMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertCollidingRandInts, AbslFlatHashMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_InsertCollidingRandInts, FollyF14FastMap);
#endif

BENCHMARK_TEMPLATE(BM_FlatHashMap_LookupRandInts, PerfettoMap_LinearProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_LookupRandInts, PerfettoMap_QuadraticProbing);
BENCHMARK_TEMPLATE(BM_FlatHashMap_LookupRandInts, StdUnorderedMap);
#if defined(PERFETTO_HASH_MAP_COMPARE_THIRD_PARTY_LIBS)
BENCHMARK_TEMPLATE(BM_FlatHashMap_LookupRandInts, RobinMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_LookupRandInts, AbslFlatHashMap);
BENCHMARK_TEMPLATE(BM_FlatHashMap_LookupRandInts, FollyF14FastMap);
#endif
