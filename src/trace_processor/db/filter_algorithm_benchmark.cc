/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include <random>

#include <benchmark/benchmark.h>

#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/column_storage.h"
#include "src/trace_processor/db/filter_algorithm.h"

namespace {

using namespace perfetto;
using namespace perfetto::trace_processor;

void SizeDetermined(benchmark::internal::Benchmark* b) {
  b->ArgsProduct({{1024, 4096, 2134589}});
}

std::vector<uint32_t> TwoSequenceLookupVec(uint32_t col_size,
                                           uint32_t first_seq_percentage) {
  static constexpr uint32_t kRandomSeed = 39;
  std::minstd_rand0 rnd_engine(kRandomSeed);

  std::vector<uint32_t> lookup(col_size);
  uint32_t second_sequence_offset = first_seq_percentage * 95 / 100;
  uint32_t first_sequence_idx = 0;
  uint32_t second_sequence_idx = 0;
  for (uint32_t i = 0; i < col_size; ++i) {
    if (rnd_engine() % col_size < second_sequence_offset) {
      lookup[i] = first_sequence_idx++;
    } else {
      lookup[i] = second_sequence_idx++;
    }
  }
  return lookup;
}

std::vector<uint32_t> Iota(uint32_t col_size) {
  std::vector<uint32_t> lookup(col_size);
  std::iota(lookup.begin(), lookup.end(), 0);
  return lookup;
}

std::vector<uint32_t> RandomVec(uint32_t col_size) {
  static constexpr uint32_t kRandomSeed = 39;
  std::minstd_rand0 rnd_engine(kRandomSeed);

  std::vector<uint32_t> lookup(col_size);
  for (uint32_t i = 0; i < col_size; ++i) {
    lookup[i] = rnd_engine() % col_size;
  }
  return lookup;
}

inline __m256i compare4(const int64_t* a, __m256i n) {
  return _mm256_cmpeq_epi64(
      _mm256_load_si256(reinterpret_cast<const __m256i*>(a)), n);
}

inline __m256i compare8(const int64_t* a, __m256i n) {
  __m256 c0 = compare4(a, n);
  __m256 c1 = compare4(a + 4, n);
  return _mm256_castps_si256(_mm256_blend_ps(c0, c1, 0xAA));
}

inline __m256i compare16(const int64_t* a, __m256i n) {
  __m256i c0 = compare8(a, n);
  __m256i c1 = compare8(a + 8, n);
  return _mm256_packs_epi32(c0, c1);
}

inline uint32_t compare32(const int64_t* a, __m256i n) {
  __m256i c0 = compare16(a, n);
  __m256i c1 = compare16(a + 16, n);
  __m256i src = _mm256_packs_epi16(c0, c1);

  src = _mm256_permute4x64_epi64(src, _MM_SHUFFLE(3, 1, 2, 0));

  const __m128i perm16 =
      _mm_setr_epi8(0, 2, 8, 10, 1, 3, 9, 11, 4, 6, 12, 14, 5, 7, 13, 15);
  const __m256i perm = _mm256_broadcastsi128_si256(perm16);
  src = _mm256_shuffle_epi8(src, perm);
  return static_cast<uint32_t>(_mm256_movemask_epi8(src));
}

uint64_t compareAndPack64(const int64_t* a, __m256i n) {
  uint64_t low = compare32(a, n);
  uint64_t high = compare32(a + 32, n);
  return low | (high << 32);
}

uint32_t RoundUpToMultipleOfPowerOfTwo(uint32_t v, uint32_t multiple) {
  PERFETTO_DCHECK((multiple & (multiple - 1)) == 0);
  return (v + (multiple - 1)) & (-multiple);
}

BitVector FilterLinear(const std::vector<int64_t>& data, int64_t res) {
  static constexpr uint8_t kTotalBitsNeeded = 64;

  uint32_t rounded = RoundUpToMultipleOfPowerOfTwo(
      static_cast<uint32_t>(data.size()), kTotalBitsNeeded);
  uint32_t div_mul = ((rounded / kTotalBitsNeeded) - 1) * kTotalBitsNeeded;

  __m256i n = _mm256_set1_epi64x(res);

  BitVector::Builder builder(div_mul);
  for (uint32_t o = 0; o < div_mul; o += kTotalBitsNeeded) {
    builder.AppendWord(compareAndPack64(&data[o], n));
  }

  uint64_t m = 0;
  for (uint32_t i = 0; i < data.size() - div_mul; ++i) {
    m |= static_cast<uint64_t>(data[i + div_mul] == res) << i;
  }
  builder.AppendWord(m);
  return std::move(builder).Build();
}

BitVector FilterLookup(const std::vector<int64_t>& data,
                       const std::vector<uint32_t>& lookup,
                       int64_t res) {
  static constexpr uint8_t kTotalBitsNeeded = 64;

  uint32_t rounded = RoundUpToMultipleOfPowerOfTwo(
      static_cast<uint32_t>(lookup.size()), kTotalBitsNeeded);
  uint32_t div_mul = ((rounded / kTotalBitsNeeded) - 1) * kTotalBitsNeeded;

  __m256i n = _mm256_set1_epi64x(res);

  BitVector::Builder builder(div_mul);
  for (uint32_t o = 0; o < div_mul; o += kTotalBitsNeeded) {
    std::array<int64_t, 64> temp;
    for (uint32_t k = 0; k < 64; ++k) {
      temp[k] = data[lookup[o + k]];
    }
    builder.AppendWord(compareAndPack64(temp.data(), n));
  }

  uint64_t m = 0;
  for (uint32_t i = 0; i < lookup.size() - div_mul; ++i) {
    m |= static_cast<uint64_t>(data[lookup[i + div_mul]] == res) << i;
  }
  builder.AppendWord(m);
  return std::move(builder).Build();
}

BitVector FilterAutoVec(const std::vector<int64_t>& data, int64_t res) {
  static constexpr uint8_t kTotalBitsNeeded = 64;

  uint32_t rounded = RoundUpToMultipleOfPowerOfTwo(
      static_cast<uint32_t>(data.size()), kTotalBitsNeeded);
  uint32_t div_mul = ((rounded / kTotalBitsNeeded) - 1) * kTotalBitsNeeded;

  BitVector::Builder builder(div_mul);
  for (uint32_t i = 0; i < div_mul; i += kTotalBitsNeeded) {
    uint64_t m = 0;
    for (uint32_t k = 0; k < 64; ++k) {
      m |= static_cast<uint64_t>(data[i + k] == res) << k;
    }
    builder.AppendWord(m);
  }

  uint64_t m = 0;
  for (uint32_t i = 0; i < data.size() - div_mul; ++i) {
    m |= static_cast<uint64_t>(data[i + div_mul] == res) << i;
  }
  builder.AppendWord(m);
  return std::move(builder).Build();
}

BitVector FilterLookupAutoVec(const std::vector<int64_t>& data,
                              const std::vector<uint32_t>& lookup,
                              int64_t res) {
  static constexpr uint8_t kTotalBitsNeeded = 64;

  uint32_t rounded = RoundUpToMultipleOfPowerOfTwo(
      static_cast<uint32_t>(lookup.size()), kTotalBitsNeeded);
  uint32_t div_mul = ((rounded / kTotalBitsNeeded) - 1) * kTotalBitsNeeded;

  BitVector::Builder builder(div_mul);
  for (uint32_t i = 0; i < div_mul; i += kTotalBitsNeeded) {
    std::array<int64_t, 64> temp;
    for (uint32_t k = 0; k < 64; ++k) {
      temp[k] = data[lookup[i + k]];
    }

    uint64_t m = 0;
    for (uint32_t k = 0; k < 64; ++k) {
      m |= static_cast<uint64_t>(temp[k] == res) << k;
    }
    builder.AppendWord(m);
  }

  uint64_t m = 0;
  for (uint32_t i = 0; i < lookup.size() - div_mul; ++i) {
    m |= static_cast<uint64_t>(data[lookup[i + div_mul]] == res) << i;
  }
  builder.AppendWord(m);
  return std::move(builder).Build();
}

}  // namespace

// Notes:
// For range range and range bv:
// Linear is essentially completely determined by number of elements filtered:
// handling of nulls/non-nulls is a rounding error.
// Therefore, cost estimation for linear should be reasonably straightforward.

static void BM_SpeedOfLight_Range_Fast(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(0));

  ColumnStorage<int64_t> storage;
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    state.ResumeTiming();
    auto res = FilterLinear(uncached, 0l);
    benchmark::DoNotOptimize(res);
  }
}

BENCHMARK(BM_SpeedOfLight_Range_Fast)->Apply(SizeDetermined);

static void BM_SpeedOfLight_Range_Range_Linear(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(0));

  ColumnStorage<int64_t> storage;
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  RowMap col_rm(0, size);
  RowMap out_rm_template(0, size);
  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    state.ResumeTiming();
    auto res = LinearFilter(uncached, 0, 0, size, FilterOp::kEq, 0l);
    benchmark::DoNotOptimize(res);
  }
}

BENCHMARK(BM_SpeedOfLight_Range_Range_Linear)->Apply(SizeDetermined);

static void BM_SpeedOfLight_FilterAutoVec(benchmark::State& state) {
  uint32_t col_size = static_cast<uint32_t>(state.range(0));

  auto storage = ColumnStorage<int64_t>();
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < col_size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    state.ResumeTiming();
    auto res = FilterAutoVec(uncached, 0l);
    benchmark::DoNotOptimize(res);
  }
}

BENCHMARK(BM_SpeedOfLight_FilterAutoVec)->Apply(SizeDetermined);

static void BM_SpeedOfLight_AvxLookup(benchmark::State& state) {
  uint32_t col_size = static_cast<uint32_t>(state.range(0));

  auto storage = ColumnStorage<int64_t>();
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < col_size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  std::vector<uint32_t> lookup = TwoSequenceLookupVec(col_size, 50);
  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    const std::vector<uint32_t> lookup_uncached = lookup;
    state.ResumeTiming();
    auto res = FilterLookup(uncached, lookup_uncached, 0l);
    benchmark::DoNotOptimize(res);
  }
}

BENCHMARK(BM_SpeedOfLight_AvxLookup)->Apply(SizeDetermined);

static void BM_SpeedOfLight_FilterLookupAutoVec(benchmark::State& state) {
  uint32_t col_size = static_cast<uint32_t>(state.range(0));

  auto storage = ColumnStorage<int64_t>();
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < col_size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  std::vector<uint32_t> lookup = TwoSequenceLookupVec(col_size, 50);
  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    const std::vector<uint32_t> lookup_uncached = lookup;
    state.ResumeTiming();
    auto res = FilterLookupAutoVec(uncached, lookup_uncached, 0l);
    benchmark::DoNotOptimize(res);
  }
}

BENCHMARK(BM_SpeedOfLight_FilterLookupAutoVec)->Apply(SizeDetermined);

static void BM_SpeedOfLight_FilterLookupAutoVec_Iota(benchmark::State& state) {
  uint32_t col_size = static_cast<uint32_t>(state.range(0));

  auto storage = ColumnStorage<int64_t>();
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < col_size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  std::vector<uint32_t> lookup = Iota(col_size);
  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    const std::vector<uint32_t> lookup_uncached = lookup;
    state.ResumeTiming();
    auto res = FilterLookupAutoVec(uncached, lookup_uncached, 0l);
    benchmark::DoNotOptimize(res);
  }
}

BENCHMARK(BM_SpeedOfLight_FilterLookupAutoVec_Iota)->Apply(SizeDetermined);

static void BM_SpeedOfLight_FilterLookupAutoVec_Random(
    benchmark::State& state) {
  uint32_t col_size = static_cast<uint32_t>(state.range(0));

  auto storage = ColumnStorage<int64_t>();
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < col_size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  std::vector<uint32_t> lookup = RandomVec(col_size);
  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    const std::vector<uint32_t> lookup_uncached = lookup;
    state.ResumeTiming();
    auto res = FilterLookupAutoVec(uncached, lookup_uncached, 0l);
    benchmark::DoNotOptimize(res);
  }
}

BENCHMARK(BM_SpeedOfLight_FilterLookupAutoVec_Random)->Apply(SizeDetermined);

static void BM_SpeedOfLight_RowMap(benchmark::State& state) {
  uint32_t col_size = static_cast<uint32_t>(state.range(0));

  auto storage = ColumnStorage<int64_t>();
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < col_size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  RowMap x(0, col_size);
  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    auto copy = x.Copy();
    state.ResumeTiming();

    RowMap out(0, col_size);
    copy.FilterInto(&out,
                    [&uncached](uint32_t idx) { return uncached[idx] == 0; });
    benchmark::DoNotOptimize(out);
  }
}

BENCHMARK(BM_SpeedOfLight_RowMap)->Apply(SizeDetermined);

static void BM_SpeedOfLight_RowMap_Bv(benchmark::State& state) {
  uint32_t col_size = static_cast<uint32_t>(state.range(0));

  auto storage = ColumnStorage<int64_t>();
  static constexpr uint32_t kRandomSeed = 42;
  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < col_size; ++i) {
    storage.Append(rnd_engine() % 100 < 50);
  }

  RowMap x(0, col_size);
  for (auto _ : state) {
    state.PauseTiming();
    const std::vector<int64_t> uncached = storage.vector();
    auto copy = x.Copy();

    RowMap out(BitVector::Range(0, col_size, [&rnd_engine](uint32_t) {
      return rnd_engine() % 100 < 50;
    }));
    state.ResumeTiming();

    copy.FilterInto(&out,
                    [&uncached](uint32_t idx) { return uncached[idx] == 0; });
    benchmark::DoNotOptimize(out);
  }
}

BENCHMARK(BM_SpeedOfLight_RowMap_Bv)->Apply(SizeDetermined);
