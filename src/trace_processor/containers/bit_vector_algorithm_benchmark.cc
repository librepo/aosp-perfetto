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

#include <random>

#include <benchmark/benchmark.h>

#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/bit_vector_iterators.h"

#include "src/trace_processor/containers/nullable_vector.h"
#include "src/trace_processor/containers/row_map.h"

namespace perfetto {
namespace trace_processor {

BitVector FilterIntFastest(const std::vector<uint32_t>& data, uint32_t res);
}
}  // namespace perfetto

namespace {

using perfetto::trace_processor::BitVector;
using perfetto::trace_processor::NullableVector;
using perfetto::trace_processor::RowMap;

bool IsBenchmarkFunctionalOnly() {
  return getenv("BENCHMARK_FUNCTIONAL_TEST_ONLY") != nullptr;
}

void BitVectorArgs(benchmark::internal::Benchmark* b) {
  std::vector<int> set_percentages;
  if (IsBenchmarkFunctionalOnly()) {
    set_percentages = std::vector<int>{50};
  } else {
    set_percentages = std::vector<int>{50};
  }

  for (int percentage : set_percentages) {
    if (IsBenchmarkFunctionalOnly()) {
      b->Args({64, percentage});
    } else {
      b->Args({1234567, percentage});
    }
  }
}

static void BM_BitVectorAlgoRange(benchmark::State& state) {
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);

  uint32_t size = static_cast<uint32_t>(state.range(0));
  uint32_t set_percentage = static_cast<uint32_t>(state.range(1));

  std::vector<uint32_t> resize_fill_pool(size);
  for (uint32_t i = 0; i < size; ++i) {
    resize_fill_pool[i] = rnd_engine() % 100 < set_percentage ? 90 : 100;
  }

  for (auto _ : state) {
    auto filler = [&resize_fill_pool](uint32_t i) PERFETTO_ALWAYS_INLINE {
      return resize_fill_pool[i] < 95;
    };
    BitVector bv = BitVector::Range(0, size, filler);
    benchmark::DoNotOptimize(bv);
  }
}
BENCHMARK(BM_BitVectorAlgoRange)->Apply(BitVectorArgs);

static void BM_BitVectorAlgoFilterFast(benchmark::State& state) {
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);

  uint32_t size = static_cast<uint32_t>(state.range(0));
  uint32_t set_percentage = static_cast<uint32_t>(state.range(1));

  std::vector<uint32_t> resize_fill_pool(size);
  for (uint32_t i = 0; i < size; ++i) {
    resize_fill_pool[i] = rnd_engine() % 100 < set_percentage ? 90 : 100;
  }

  std::vector<uint8_t> res(size);
  for (auto _ : state) {
    benchmark::DoNotOptimize(
        perfetto::trace_processor::FilterIntFastest(resize_fill_pool, 95));
  }
}
BENCHMARK(BM_BitVectorAlgoFilterFast)->Apply(BitVectorArgs);

static void BM_BitVectorAlgoCmpThenRange(benchmark::State& state) {
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);

  uint32_t size = static_cast<uint32_t>(state.range(0));
  uint32_t set_percentage = static_cast<uint32_t>(state.range(1));

  std::vector<uint32_t> resize_fill_pool(size);
  for (uint32_t i = 0; i < size; ++i) {
    resize_fill_pool[i] = rnd_engine() % 100 < set_percentage ? 90 : 100;
  }

  std::vector<uint8_t> res(size);
  for (auto _ : state) {
    for (uint32_t i = 0; i < size; ++i) {
      res[i] = resize_fill_pool[i] < 95;
    }
    auto filler = [&res](uint32_t i) PERFETTO_ALWAYS_INLINE { return res[i]; };
    BitVector bv = BitVector::Range(0, size, filler);
  }
}
BENCHMARK(BM_BitVectorAlgoCmpThenRange)->Apply(BitVectorArgs);

}  // namespace
