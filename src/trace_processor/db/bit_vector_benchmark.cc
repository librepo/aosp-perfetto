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

#include "src/trace_processor/db/bit_vector.h"
#include "test/gtest_and_gmock.h"

static void BM_BitVectorAppend(benchmark::State& state) {
  perfetto::trace_processor::BitVector bv;

  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (auto _ : state) {
    bool value = rnd_engine() % 2;
    bv.Append(value);
  }
}
BENCHMARK(BM_BitVectorAppend);

static void BM_BitVectorSet(benchmark::State& state) {
  perfetto::trace_processor::BitVector bv;

  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < 123456; ++i) {
    bool value = rnd_engine() % 2;
    bv.Append(value);
  }

  for (auto _ : state) {
    bv.Set(rnd_engine() % 123456, rnd_engine() % 2);
  }
}
BENCHMARK(BM_BitVectorSet);

static void BM_BitVectorIndexOfNthSet(benchmark::State& state) {
  perfetto::trace_processor::BitVector bv;
  std::vector<uint32_t> iv;

  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < 123456; ++i) {
    bool value = rnd_engine() % 2;
    bv.Append(value);

    if (value)
      iv.emplace_back(i);
  }

  for (auto _ : state) {
    ASSERT_EQ(bv.IndexOfNthSet(123), iv[123]);
    ASSERT_EQ(bv.IndexOfNthSet(456), iv[456]);
    ASSERT_EQ(bv.IndexOfNthSet(789), iv[789]);
    ASSERT_EQ(bv.IndexOfNthSet(1234), iv[1234]);
    ASSERT_EQ(bv.IndexOfNthSet(5678), iv[5678]);
    ASSERT_EQ(bv.IndexOfNthSet(9012), iv[9012]);
    ASSERT_EQ(bv.IndexOfNthSet(0), iv[0]);
    ASSERT_EQ(bv.IndexOfNthSet(567), iv[567]);
  }
}
BENCHMARK(BM_BitVectorIndexOfNthSet);

static void BM_BitVectorGetNumBitsSet(benchmark::State& state) {
  perfetto::trace_processor::BitVector bv;
  uint32_t count = 0;

  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < 123456; ++i) {
    bool value = rnd_engine() % 2;
    bv.Append(value);

    if (value)
      count++;
  }

  for (auto _ : state) {
    ASSERT_EQ(bv.GetNumBitsSet(), count);
  }
}
BENCHMARK(BM_BitVectorGetNumBitsSet);
