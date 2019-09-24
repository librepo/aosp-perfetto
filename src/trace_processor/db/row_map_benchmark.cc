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

#include "src/trace_processor/db/row_map.h"

using perfetto::trace_processor::BitVector;
using perfetto::trace_processor::RowMap;

namespace {

std::vector<uint32_t> CreateRandomIndexVector(uint32_t size, uint32_t mod) {
  static constexpr uint32_t kRandomSeed = 476;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  std::vector<uint32_t> rows(size);
  for (uint32_t i = 0; i < size; ++i) {
    rows[i] = rnd_engine() % mod;
  }
  return rows;
}

RowMap CreateRandomBitVectorRowMap(uint32_t size) {
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  BitVector bv;
  for (uint32_t i = 0; i < size; ++i) {
    bv.Append(rnd_engine() % 2);
  }
  return RowMap(std::move(bv));
}

RowMap CreateRandomIndexVectorRowMap(uint32_t size) {
  return RowMap(CreateRandomIndexVector(size, size));
}

std::vector<uint32_t> CreateRandomIndexVectorFromRowMap(const RowMap& rm,
                                                        uint32_t size) {
  static constexpr uint32_t kRandomSeed = 43;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  std::vector<uint32_t> rows(size);
  uint32_t mod = rm.size();
  for (uint32_t i = 0; i < size; ++i) {
    rows[i] = rm.Get(rnd_engine() % mod);
  }
  return rows;
}

}  // namespace

static void BM_RowMapBitVectorGet(benchmark::State& state) {
  static constexpr uint32_t kPoolSize = 100000;
  static constexpr uint32_t kSize = 123456;

  RowMap rm = CreateRandomBitVectorRowMap(kSize);
  auto pool_vec = CreateRandomIndexVector(kPoolSize, rm.size());

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.Get(pool_vec[pool_idx]));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapBitVectorGet);

static void BM_RowMapIndexVectorGet(benchmark::State& state) {
  static constexpr uint32_t kPoolSize = 100000;
  static constexpr uint32_t kSize = 123456;

  RowMap rm = CreateRandomIndexVectorRowMap(kSize);
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.Get(pool_vec[pool_idx]));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapIndexVectorGet);

static void BM_RowMapBitVectorIndexOf(benchmark::State& state) {
  static constexpr uint32_t kPoolSize = 100000;
  static constexpr uint32_t kSize = 123456;

  RowMap rm = CreateRandomBitVectorRowMap(kSize);
  auto pool_vec = CreateRandomIndexVectorFromRowMap(rm, kPoolSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.IndexOf(pool_vec[pool_idx]));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapBitVectorIndexOf);

static void BM_RowMapIndexVectorIndexOf(benchmark::State& state) {
  static constexpr uint32_t kPoolSize = 100000;
  static constexpr uint32_t kSize = 123456;

  RowMap rm = CreateRandomIndexVectorRowMap(kSize);
  auto pool_vec = CreateRandomIndexVectorFromRowMap(rm, kPoolSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.IndexOf(pool_vec[pool_idx]));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapIndexVectorIndexOf);

static void BM_RowMapBitVectorAdd(benchmark::State& state) {
  static constexpr uint32_t kPoolSize = 100000;
  static constexpr uint32_t kSize = 123456;

  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  RowMap rm{BitVector()};
  uint32_t pool_idx = 0;
  for (auto _ : state) {
    rm.Add(pool_vec[pool_idx]);
    pool_idx = (pool_idx + 1) % kPoolSize;
    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapBitVectorAdd);

static void BM_RowMapIndexVectorAdd(benchmark::State& state) {
  static constexpr uint32_t kPoolSize = 100000;
  static constexpr uint32_t kSize = 123456;

  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  RowMap rm{std::vector<uint32_t>()};
  uint32_t pool_idx = 0;
  for (auto _ : state) {
    rm.Add(pool_vec[pool_idx]);
    pool_idx = (pool_idx + 1) % kPoolSize;
    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapIndexVectorAdd);
