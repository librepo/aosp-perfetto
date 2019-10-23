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

static constexpr uint32_t kPoolSize = 100000;
static constexpr uint32_t kSize = 123456;

RowMap CreateRandomRange(uint32_t end) {
  static constexpr uint32_t kRandomSeed = 32;
  std::minstd_rand0 rnd_engine(kRandomSeed);

  uint32_t start = rnd_engine() % end;
  uint32_t size = rnd_engine() % (end - start);
  return RowMap(start, start + size);
}

std::vector<uint32_t> CreateRandomIndexVector(uint32_t size, uint32_t mod) {
  static constexpr uint32_t kRandomSeed = 476;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  std::vector<uint32_t> rows(size);
  for (uint32_t i = 0; i < size; ++i) {
    rows[i] = rnd_engine() % mod;
  }
  return rows;
}

BitVector CreateRandomBitVector(uint32_t size) {
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  BitVector bv;
  for (uint32_t i = 0; i < size; ++i) {
    if (rnd_engine() % 2) {
      bv.AppendTrue();
    } else {
      bv.AppendFalse();
    }
  }
  return bv;
}

}  // namespace

static void BM_RowMapRangeGet(benchmark::State& state) {
  RowMap rm(CreateRandomRange(kSize));
  auto pool_vec = CreateRandomIndexVector(kPoolSize, rm.size());

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.Get(pool_vec[pool_idx]));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapRangeGet);

static void BM_RowMapBvGet(benchmark::State& state) {
  RowMap rm(CreateRandomBitVector(kSize));
  auto pool_vec = CreateRandomIndexVector(kPoolSize, rm.size());

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.Get(pool_vec[pool_idx]));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapBvGet);

static void BM_RowMapIvGet(benchmark::State& state) {
  RowMap rm(CreateRandomIndexVector(kSize, kSize));
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.Get(pool_vec[pool_idx]));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapIvGet);

// TODO(lalitm): add benchmarks for IndexOf after BitVector is made faster.
// We can't add them right now because they are just too slow to run.

static void BM_RowMapRangeAdd(benchmark::State& state) {
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    RowMap rm(0, 0);
    rm.Add(pool_vec[pool_idx]);
    pool_idx = (pool_idx + 1) % kPoolSize;

    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapRangeAdd);

static void BM_RowMapBvAdd(benchmark::State& state) {
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    state.PauseTiming();
    RowMap rm(BitVector{});
    state.ResumeTiming();

    rm.Add(pool_vec[pool_idx]);
    pool_idx = (pool_idx + 1) % kPoolSize;

    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapBvAdd);

static void BM_RowMapIvAdd(benchmark::State& state) {
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  RowMap rm(std::vector<uint32_t>{});
  uint32_t pool_idx = 0;
  for (auto _ : state) {
    rm.Add(pool_vec[pool_idx]);
    pool_idx = (pool_idx + 1) % kPoolSize;
    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapIvAdd);

static void BM_RowMapSelectRangeWithRange(benchmark::State& state) {
  RowMap rm(CreateRandomRange(kSize));
  RowMap selector(CreateRandomRange(rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectRangeWithRange);

static void BM_RowMapSelectRangeWithBv(benchmark::State& state) {
  RowMap rm(CreateRandomRange(kSize));
  RowMap selector(CreateRandomBitVector(rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectRangeWithBv);

static void BM_RowMapSelectRangeWithIv(benchmark::State& state) {
  RowMap rm(CreateRandomRange(kSize));
  RowMap selector(CreateRandomIndexVector(rm.size(), rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectRangeWithIv);

static void BM_RowMapSelectBvWithRange(benchmark::State& state) {
  RowMap rm(CreateRandomBitVector(kSize));
  RowMap selector(CreateRandomRange(rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectBvWithRange);

static void BM_RowMapSelectBvWithBv(benchmark::State& state) {
  RowMap rm(CreateRandomBitVector(kSize));
  RowMap selector(CreateRandomBitVector(rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectBvWithBv);

static void BM_RowMapSelectBvWithIv(benchmark::State& state) {
  RowMap rm(CreateRandomBitVector(kSize));
  RowMap selector(CreateRandomIndexVector(rm.size(), rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectBvWithIv);

static void BM_RowMapSelectIvWithRange(benchmark::State& state) {
  RowMap rm(CreateRandomIndexVector(kSize, kSize));
  RowMap selector(CreateRandomRange(rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectIvWithRange);

static void BM_RowMapSelectIvWithBv(benchmark::State& state) {
  RowMap rm(CreateRandomIndexVector(kSize, kSize));
  RowMap selector(CreateRandomBitVector(rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectIvWithBv);

static void BM_RowMapSelectIvWithIv(benchmark::State& state) {
  RowMap rm(CreateRandomIndexVector(kSize, kSize));
  RowMap selector(CreateRandomIndexVector(rm.size(), rm.size()));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectIvWithIv);

static void BM_RowMapRangeRemoveIf(benchmark::State& state) {
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    state.PauseTiming();
    RowMap rm(CreateRandomRange(kSize));
    state.ResumeTiming();

    auto fn = [&pool_vec, pool_idx](uint32_t row) {
      return (row % pool_vec[pool_idx]) != 0;
    };
    rm.RemoveIf(fn);
    pool_idx = (pool_idx + 1) % kPoolSize;
    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapRangeRemoveIf);

static void BM_RowMapBvRemoveIf(benchmark::State& state) {
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  uint32_t pool_idx = 0;
  for (auto _ : state) {
    state.PauseTiming();
    RowMap rm(CreateRandomBitVector(kSize));
    state.ResumeTiming();

    auto fn = [&pool_vec, pool_idx](uint32_t row) {
      return (row % pool_vec[pool_idx]) != 0;
    };
    rm.RemoveIf(fn);
    pool_idx = (pool_idx + 1) % kPoolSize;

    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapBvRemoveIf);

// While the above benchmarks test all the various codepaths in the
// implementation directly, the below benchmarks test interesting cases which
// come up in real world usage of trace processor.

static void BM_RowMapConstructLargeAllRows(benchmark::State& state) {
  // This benchmark tests the situation where a large RowMap with all rows
  // set is created. This situation happens every time we execute query as
  // we create a RowMap to store the result of filtering.
  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  // TODO(lalitm): when we switch to using a ranged RowMap in our production
  // code, also change to using a range here.
  uint32_t pool_idx = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(RowMap(BitVector(pool_vec[pool_idx], true)));
    pool_idx = (pool_idx + 1) % kPoolSize;
  }
}
BENCHMARK(BM_RowMapConstructLargeAllRows);

static void BM_RowMapRangeAddAllRows(benchmark::State& state) {
  // This benchmark tests the situation where a RowMap has all the rows
  // selected and all Add calls occur at the exact end of the range. This
  // can happen at ingestion time where the last RowMap for a table (which
  // points to itself), will continously append rows to the end of the RowMap.

  auto pool_vec = CreateRandomIndexVector(kPoolSize, kSize);

  // TODO(lalitm): when we switch to using a ranged RowMap in our production
  // code, also change to using a range here.
  uint32_t pool_idx = 0;
  for (auto _ : state) {
    state.PauseTiming();
    RowMap rm(BitVector(pool_vec[pool_idx], true));
    state.ResumeTiming();

    rm.Add(pool_vec[pool_idx]);
    pool_idx = (pool_idx + 1) % kPoolSize;

    benchmark::ClobberMemory();
  }
}
BENCHMARK(BM_RowMapRangeAddAllRows);

static void BM_RowMapSelectSingleRow(benchmark::State& state) {
  // This benchmark tests the performance of selecting just a single
  // row of a RowMap. We specially test this case as it occurs on every join
  // based on id originating from SQLite; nested subqueries will be performed
  // on the id column and will select just a single row.
  RowMap rm(CreateRandomBitVector(kSize));

  static constexpr uint32_t kRandomSeed = 123;
  std::minstd_rand0 rnd_engine(kRandomSeed);

  // TODO(lalitm): when we switch to using a ranged RowMap in our production
  // code, also change to using a range here.
  BitVector bv(rm.size(), false);
  bv.Set(rnd_engine() % bv.size());
  RowMap selector(std::move(bv));

  for (auto _ : state) {
    benchmark::DoNotOptimize(rm.SelectRows(selector));
  }
}
BENCHMARK(BM_RowMapSelectSingleRow);
