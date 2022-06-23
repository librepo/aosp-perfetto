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
using perfetto::trace_processor::BitVector;
using perfetto::trace_processor::ColumnStorage;
using perfetto::trace_processor::FilterOp;
using perfetto::trace_processor::RowMap;

bool ShouldBenchmarkAlgorithms() {
  return getenv("BENCHMARK_TP_ALGORITHMS") != nullptr;
}

void NullableArgs(benchmark::internal::Benchmark* b) {
  if (ShouldBenchmarkAlgorithms()) {
    std::vector<int64_t> percents = {1, 5, 25, 50, 75, 95, 99};
    b->ArgsProduct({percents, percents, percents});
  } else {
    b->ArgsProduct({{50}, {50}, {50}});
  }
}

void NonNullArgs(benchmark::internal::Benchmark* b) {
  if (ShouldBenchmarkAlgorithms()) {
    std::vector<int64_t> percents = {1, 5, 25, 50, 75, 95, 99};
    b->ArgsProduct({percents, percents});
  } else {
    b->ArgsProduct({{50}, {50}});
  }
}

struct RangeFactory {
  RowMap operator()(uint32_t size, std::minstd_rand0&, uint32_t percentage) {
    uint32_t new_size = size * percentage / 100;
    uint32_t start = size / 2 - new_size / 2;
    uint32_t end = size / 2 + new_size / 2;
    return RowMap(start, end);
  }
};
struct BitVectorFactory {
  RowMap operator()(uint32_t size,
                    std::minstd_rand0& rnd_engine,
                    uint32_t percentage) {
    return RowMap(
        BitVector::Range(0, size, [&rnd_engine, percentage](uint32_t) {
          return rnd_engine() % 100 < percentage;
        }));
  }
};
struct IndexVectorFactory {
  RowMap operator()(uint32_t size,
                    std::minstd_rand0& rnd_engine,
                    uint32_t percentage) {
    uint32_t vec_size = size / 100 * percentage;

    std::vector<uint32_t> vec(vec_size);
    for (uint32_t i = 0; i < vec_size; ++i) {
      vec[i] = rnd_engine() % size;
    }
    return RowMap(std::move(vec));
  }
};
struct OrderedIndexVectorFactory {
  RowMap operator()(uint32_t size,
                    std::minstd_rand0& rnd_engine,
                    uint32_t percentage) {
    auto bv = BitVector::Range(0, size, [&rnd_engine, percentage](uint32_t) {
      return rnd_engine() % 100 < percentage;
    });

    std::vector<uint32_t> vec(bv.CountSetBits());
    for (auto it = bv.IterateSetBits(); it; it.Next()) {
      vec[it.ordinal()] = it.index();
    }
    return RowMap(std::move(vec));
  }
};

struct DenseFactory {
  ColumnStorage<base::Optional<int64_t>> operator()() {
    return ColumnStorage<base::Optional<int64_t>>::Create<true>();
  }
};
struct SparseFactory {
  ColumnStorage<base::Optional<int64_t>> operator()() {
    return ColumnStorage<base::Optional<int64_t>>::Create<false>();
  }
};

struct RowMapNonNullAlgorithm {
  RowMap operator()(const ColumnStorage<int64_t>& storage,
                    const RowMap& col_rm,
                    RowMap out_rm,
                    int64_t lookup_value) {
    col_rm.FilterInto(&out_rm, [&storage, lookup_value](uint32_t i) {
      return storage.Get(i) == lookup_value;
    });
    return out_rm;
  }
};

struct RowMapNullableAlgorithm {
  RowMap operator()(const ColumnStorage<base::Optional<int64_t>>& storage,
                    const RowMap& col_rm,
                    RowMap out_rm,
                    int64_t lookup_value) {
    col_rm.FilterInto(&out_rm, [&storage, lookup_value](uint32_t i) {
      base::Optional<int64_t> res = storage.Get(i);
      return res && *res == lookup_value;
    });
    return out_rm;
  }
};

struct LinearFilterFn {
  template <typename Storage,
            typename ColumnRowMap,
            typename ResultRowMap,
            typename T>
  RowMap operator()(const Storage& s,
                    ColumnRowMap c,
                    ResultRowMap r,
                    FilterOp op,
                    T cmp) {
    return LinearFilter(s, c, std::move(r), op, cmp);
  }
};

struct LookupFilterFn {
  template <typename Storage,
            typename ColumnRowMap,
            typename ResultRowMap,
            typename T>
  RowMap operator()(const Storage& s,
                    ColumnRowMap c,
                    ResultRowMap r,
                    FilterOp op,
                    T cmp) {
    base::ignore_result(s, c, r, op, cmp);
    return RowMap();
    // return LookupFilter(s, c, std::move(r), op, cmp);
  }
};

}  // namespace

template <typename Storage, typename FilterFn>
struct NewFilter {
  using T = typename Storage::stored_type;

  RowMap operator()(const Storage& storage,
                    const RowMap& col_rm,
                    RowMap out_rm,
                    T cmp) {
    FilterOp op = FilterOp::kEq;
    RowMap out;
    switch (col_rm.mode()) {
      case RowMap::Mode::kRange:
        switch (out_rm.mode()) {
          case RowMap::Mode::kRange:
            PERFETTO_CHECK(out_rm.size() <= col_rm.size());
            out = FilterFn()(storage, column_rowmap::Range{col_rm.AsRange()},
                             result_rowmap::Range{out_rm.AsRange()}, op, cmp);
            break;
          case RowMap::Mode::kBitVector:
            PERFETTO_CHECK(out_rm.AsBitVector().size() <= col_rm.size());
            out = FilterFn()(
                storage, column_rowmap::Range{col_rm.AsRange()},
                result_rowmap::BitVector{std::move(out_rm.AsBitVector())}, op,
                cmp);
            break;
          case RowMap::Mode::kIndexVector:
            out = FilterFn()(
                storage, column_rowmap::Range{col_rm.AsRange()},
                result_rowmap::IndexVector{std::move(out_rm.AsIndexVector())},
                op, cmp);
            break;
        }
        break;
      case RowMap::Mode::kBitVector:
        switch (out_rm.mode()) {
          case RowMap::Mode::kRange:
            PERFETTO_CHECK(out_rm.size() <= col_rm.size());
            out = FilterFn()(storage,
                             column_rowmap::BitVector{col_rm.AsBitVector()},
                             result_rowmap::Range{out_rm.AsRange()}, op, cmp);
            break;
          case RowMap::Mode::kBitVector:
            PERFETTO_CHECK(out_rm.AsBitVector().size() <= col_rm.size());
            out = FilterFn()(
                storage, column_rowmap::BitVector{col_rm.AsBitVector()},
                result_rowmap::BitVector{std::move(out_rm.AsBitVector())}, op,
                cmp);
            break;
          case RowMap::Mode::kIndexVector:
            out = FilterFn()(
                storage, column_rowmap::BitVector{col_rm.AsBitVector()},
                result_rowmap::IndexVector{std::move(out_rm.AsIndexVector())},
                op, cmp);
            break;
        }
        break;
      case RowMap::Mode::kIndexVector:
        switch (out_rm.mode()) {
          case RowMap::Mode::kRange:
            out = FilterFn()(storage,
                             column_rowmap::IndexVector{col_rm.AsIndexVector()},
                             result_rowmap::Range{out_rm.AsRange()}, op, cmp);
            break;
          case RowMap::Mode::kBitVector:
            out = FilterFn()(
                storage, column_rowmap::IndexVector{col_rm.AsIndexVector()},
                result_rowmap::BitVector{std::move(out_rm.AsBitVector())}, op,
                cmp);
            break;
          case RowMap::Mode::kIndexVector:
            out = FilterFn()(
                storage, column_rowmap::IndexVector{col_rm.AsIndexVector()},
                result_rowmap::IndexVector{std::move(out_rm.AsIndexVector())},
                op, cmp);
            break;
        }
        break;
    }
    return out;
  }
};

template <typename Algorithm, typename ColumnFactory, typename OutputFactory>
static void BM_FilterAlgorithm_NonNull(benchmark::State& state) {
  ColumnStorage<int64_t> storage;

  uint32_t col_percentage = static_cast<uint32_t>(state.range(0));
  uint32_t out_percentage = static_cast<uint32_t>(state.range(1));

  static constexpr uint32_t kMaxColumnValue = 1024;
  static constexpr uint32_t kColumnSize = 2134589;
  static constexpr uint32_t kRandomSeed = 42;

  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < kColumnSize; ++i) {
    storage.Append(rnd_engine() % kMaxColumnValue);
  }

  RowMap column_rm = ColumnFactory()(kColumnSize, rnd_engine, col_percentage);
  RowMap out_rm_template =
      OutputFactory()(column_rm.size(), rnd_engine, out_percentage);
  for (auto _ : state) {
    auto ret = Algorithm()(storage, column_rm, out_rm_template.Copy(),
                           kMaxColumnValue / 2);
    benchmark::DoNotOptimize(ret);
  }
}

#define NON_NULL_BENCHMARK(COL_FACTORY, OUT_FACTORY)                     \
  BENCHMARK_TEMPLATE(BM_FilterAlgorithm_NonNull,                         \
                     NewFilter<ColumnStorage<int64_t>, LinearFilterFn>,  \
                     COL_FACTORY, OUT_FACTORY)                           \
      ->Apply(NonNullArgs);                                              \
  BENCHMARK_TEMPLATE(BM_FilterAlgorithm_NonNull,                         \
                     NewFilter<ColumnStorage<int64_t>, LookupFilterFn>,  \
                     COL_FACTORY, OUT_FACTORY)                           \
      ->Apply(NonNullArgs);                                              \
  BENCHMARK_TEMPLATE(BM_FilterAlgorithm_NonNull, RowMapNonNullAlgorithm, \
                     COL_FACTORY, OUT_FACTORY)                           \
      ->Apply(NonNullArgs)

NON_NULL_BENCHMARK(RangeFactory, RangeFactory);
NON_NULL_BENCHMARK(RangeFactory, BitVectorFactory);
NON_NULL_BENCHMARK(RangeFactory, OrderedIndexVectorFactory);

NON_NULL_BENCHMARK(BitVectorFactory, RangeFactory);
NON_NULL_BENCHMARK(BitVectorFactory, BitVectorFactory);
NON_NULL_BENCHMARK(BitVectorFactory, OrderedIndexVectorFactory);

NON_NULL_BENCHMARK(IndexVectorFactory, RangeFactory);
NON_NULL_BENCHMARK(IndexVectorFactory, BitVectorFactory);
NON_NULL_BENCHMARK(IndexVectorFactory, OrderedIndexVectorFactory);

template <typename Algorithm,
          typename StorageFactory,
          typename ColumnFactory,
          typename OutputFactory>
static void BM_FilterAlgorithm_Nullable(benchmark::State& state) {
  auto storage = StorageFactory()();

  uint32_t col_percentage = static_cast<uint32_t>(state.range(0));
  uint32_t out_percentage = static_cast<uint32_t>(state.range(1));
  uint32_t null_set_percentage = static_cast<uint32_t>(state.range(2));

  static constexpr uint32_t kMaxColumnValue = 1024;
  static constexpr uint32_t kColumnSize = 2134589;
  static constexpr uint32_t kRandomSeed = 42;

  std::minstd_rand0 rnd_engine(kRandomSeed);
  for (uint32_t i = 0; i < kColumnSize; ++i) {
    if (rnd_engine() % 100 < null_set_percentage) {
      storage.Append(rnd_engine() % kMaxColumnValue);
    } else {
      storage.Append(base::nullopt);
    }
  }

  RowMap column_rm = ColumnFactory()(kColumnSize, rnd_engine, col_percentage);
  RowMap out_rm_template =
      OutputFactory()(column_rm.size(), rnd_engine, out_percentage);
  for (auto _ : state) {
    auto res = Algorithm()(storage, column_rm, out_rm_template.Copy(),
                           kMaxColumnValue / 2);
    benchmark::DoNotOptimize(res);
  }
}

#define DENSE_NULLABLE_BENCHMARK(COL_FACTORY, OUT_FACTORY)                 \
  BENCHMARK_TEMPLATE(                                                      \
      BM_FilterAlgorithm_Nullable,                                         \
      NewFilter<ColumnStorage<base::Optional<int64_t>>, LinearFilterFn>,   \
      DenseFactory, COL_FACTORY, OUT_FACTORY)                              \
      ->Apply(NullableArgs);                                               \
  BENCHMARK_TEMPLATE(                                                      \
      BM_FilterAlgorithm_Nullable,                                         \
      NewFilter<ColumnStorage<base::Optional<int64_t>>, LookupFilterFn>,   \
      DenseFactory, COL_FACTORY, OUT_FACTORY)                              \
      ->Apply(NullableArgs);                                               \
  BENCHMARK_TEMPLATE(BM_FilterAlgorithm_Nullable, RowMapNullableAlgorithm, \
                     DenseFactory, COL_FACTORY, OUT_FACTORY)               \
      ->Apply(NullableArgs)

DENSE_NULLABLE_BENCHMARK(RangeFactory, RangeFactory);
DENSE_NULLABLE_BENCHMARK(RangeFactory, BitVectorFactory);
DENSE_NULLABLE_BENCHMARK(RangeFactory, OrderedIndexVectorFactory);

DENSE_NULLABLE_BENCHMARK(BitVectorFactory, RangeFactory);
DENSE_NULLABLE_BENCHMARK(BitVectorFactory, BitVectorFactory);
DENSE_NULLABLE_BENCHMARK(BitVectorFactory, OrderedIndexVectorFactory);

DENSE_NULLABLE_BENCHMARK(IndexVectorFactory, RangeFactory);
DENSE_NULLABLE_BENCHMARK(IndexVectorFactory, BitVectorFactory);
DENSE_NULLABLE_BENCHMARK(IndexVectorFactory, OrderedIndexVectorFactory);

#define SPARSE_NULLABLE_BENCHMARK(COL_FACTORY, OUT_FACTORY)                \
  BENCHMARK_TEMPLATE(                                                      \
      BM_FilterAlgorithm_Nullable,                                         \
      NewFilter<ColumnStorage<base::Optional<int64_t>>, LinearFilterFn>,   \
      SparseFactory, COL_FACTORY, OUT_FACTORY)                             \
      ->Apply(NullableArgs);                                               \
  BENCHMARK_TEMPLATE(                                                      \
      BM_FilterAlgorithm_Nullable,                                         \
      NewFilter<ColumnStorage<base::Optional<int64_t>>, LookupFilterFn>,   \
      SparseFactory, COL_FACTORY, OUT_FACTORY)                             \
      ->Apply(NullableArgs);                                               \
  BENCHMARK_TEMPLATE(BM_FilterAlgorithm_Nullable, RowMapNullableAlgorithm, \
                     SparseFactory, COL_FACTORY, OUT_FACTORY)              \
      ->Apply(NullableArgs)

SPARSE_NULLABLE_BENCHMARK(RangeFactory, RangeFactory);
SPARSE_NULLABLE_BENCHMARK(RangeFactory, BitVectorFactory);
SPARSE_NULLABLE_BENCHMARK(RangeFactory, OrderedIndexVectorFactory);

SPARSE_NULLABLE_BENCHMARK(BitVectorFactory, RangeFactory);
SPARSE_NULLABLE_BENCHMARK(BitVectorFactory, BitVectorFactory);
SPARSE_NULLABLE_BENCHMARK(BitVectorFactory, OrderedIndexVectorFactory);

SPARSE_NULLABLE_BENCHMARK(IndexVectorFactory, RangeFactory);
SPARSE_NULLABLE_BENCHMARK(IndexVectorFactory, BitVectorFactory);
SPARSE_NULLABLE_BENCHMARK(IndexVectorFactory, OrderedIndexVectorFactory);
