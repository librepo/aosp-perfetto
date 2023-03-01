/*
 * Copyright (C) 2023 The Android Open Source Project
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
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/base/test/utils.h"

#include <benchmark/benchmark.h>
#include "src/trace_processor/tables/filtering_v2.h"
#include "src/trace_processor/tables/macros.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace {

#define PERFETTO_TP_RANDOM_TABLE(NAME, PARENT, C) \
  NAME(RandomTable, "random_table")               \
  PERFETTO_TP_ROOT_TABLE(PARENT, C)               \
  C(uint32_t, nums_sorted, Column::Flag::kSorted) \
  C(uint32_t, nums)                               \
  C(base::Optional<uint32_t>, nums_nullable)

PERFETTO_TP_TABLE(PERFETTO_TP_RANDOM_TABLE);

RandomTable::~RandomTable() = default;

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto

namespace {

using namespace perfetto;
using perfetto::trace_processor::Column;
using perfetto::trace_processor::Constraint;
using perfetto::trace_processor::StringPool;
using perfetto::trace_processor::tables::SliceTable;
using perfetto::trace_processor::tables::ThreadTrackTable;
using trace_processor::FilterOp;
using trace_processor::RowMap;
using trace_processor::SqlValue;

enum FilteringVersion { V1, V2 };

// Benchmarking real table

std::vector<std::string> SplitCSVLine(const std::string& line) {
  std::vector<std::string> output;
  uint32_t start = 0;
  bool in_string = false;

  for (uint32_t i = 0; i < line.size(); ++i) {
    if (!in_string && line[i] == ',') {
      output.emplace_back(&line[start], i - 1 - start);
      start += 1;
      continue;
    }
    if (line[i] == '"')
      in_string = !in_string;
  }

  if (start < line.size())
    output.emplace_back(&line[start], line.size() - start);

  return output;
}

std::vector<SliceTable::Row> LoadRowsFromCSV() {
  std::vector<SliceTable::Row> rows;
  std::string table_csv;
  static const char kTestTrace[] = "test/data/example_android_trace_30s.csv";
  perfetto::base::ReadFile(perfetto::base::GetTestDataPath(kTestTrace),
                           &table_csv);
  PERFETTO_CHECK(!table_csv.empty());

  std::vector<std::string> rows_strings = base::SplitString(table_csv, "\n");
  for (size_t i = 1; i < rows_strings.size(); ++i) {
    std::vector<std::string> row_vec = SplitCSVLine(rows_strings[i]);
    SliceTable::Row row;
    PERFETTO_CHECK(row_vec.size() >= 12);
    row.ts = *base::StringToInt64(row_vec[2]);
    row.dur = *base::StringToInt64(row_vec[3]);
    row.track_id = ThreadTrackTable::Id(*base::StringToUInt32(row_vec[4]));
    row.depth = *base::StringToUInt32(row_vec[7]);
    row.stack_id = *base::StringToInt32(row_vec[8]);
    row.parent_stack_id = *base::StringToInt32(row_vec[9]);
    row.arg_set_id = *base::StringToUInt32(row_vec[11]);
    rows.emplace_back(row);
  }
  return rows;
}

struct SizedTable {
  explicit SizedTable(int64_t size) : table_{&pool_, nullptr} {
    auto rows = LoadRowsFromCSV();
    PERFETTO_CHECK(size < static_cast<int64_t>(rows.size()));
    for (uint32_t i = 0; i < size; ++i) {
      table_.Insert(rows[i]);
    }
  }
  StringPool pool_;
  SliceTable table_;
};

RowMap FilterV1(const Column& column, Constraint c, uint32_t size) {
  RowMap rm(0, size);
  column.FilterInto(c.op, c.value, &rm);
  return rm;
}

RowMap FilterV2(const Column& column, Constraint c, uint32_t size) {
  RowMap rm(0, size);
  perfetto::trace_processor::filter_v2::Filter_v2(column, c.op, c.value, rm);
  return rm;
}

static void BenchmarkForV2(benchmark::State& state,
                           const Column& col,
                           Constraint c,
                           uint32_t size) {
  for (auto _ : state) {
    auto start = std::chrono::high_resolution_clock::now();
    benchmark::DoNotOptimize(FilterV2(col, c, size));
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed_seconds =
        std::chrono::duration_cast<std::chrono::duration<double>>(end - start)
            .count();
    state.counters["RowsPerSec"] = size / elapsed_seconds;
    state.SetIterationTime(elapsed_seconds);
  }
}

static void BenchmarkForV1(benchmark::State& state,
                           const Column& col,
                           Constraint c,
                           uint32_t size) {
  for (auto _ : state) {
    auto start = std::chrono::high_resolution_clock::now();
    benchmark::DoNotOptimize(FilterV1(col, c, size));
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed_seconds =
        std::chrono::duration_cast<std::chrono::duration<double>>(end - start)
            .count();
    state.counters["RowsPerSec"] = size / elapsed_seconds;
    state.SetIterationTime(elapsed_seconds);
  }
}

static void BM_FilterReal(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  SizedTable table(size);

  auto durs = table.table_.dur().ToVectorForTesting();
  Constraint c(table.table_.dur().ge(durs[0]));
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterReal)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{100, 1000, 10000}})
    ->UseManualTime();

static void BM_FilterRealNullable(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  SizedTable table(size);

  Constraint c(table.table_.dur().ge(1000));
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterRealNullable)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{100, 1000, 10000}})
    ->UseManualTime();

static void BM_FilterRealSorted(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  SizedTable table(size);

  auto timestamps = table.table_.ts().ToVectorForTesting();
  Constraint c(table.table_.ts().ge(timestamps[timestamps.size() / 2]));
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterRealSorted)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{100, 1000, 10000}})
    ->UseManualTime();

// Benchmarking random table

using perfetto::trace_processor::RandomTable;

std::vector<base::Optional<uint32_t>> RandomOptional(
    uint32_t size,
    uint32_t not_null_percent) {
  std::vector<base::Optional<uint32_t>> vect(size, base::nullopt);
  std::minstd_rand0 rnd_engine(42);

  for (uint32_t i = 0; i < (size * not_null_percent) / 100; i++) {
    uint32_t index = rnd_engine() % size;
    vect[index] = static_cast<uint32_t>(rnd_engine());
  }
  return vect;
}

struct SizedRandomTable {
  explicit SizedRandomTable(uint32_t size, uint32_t not_null_percent)
      : table_{&pool_, nullptr} {
    std::minstd_rand0 rnd_engine(42);
    auto random_opt_vect = RandomOptional(size, not_null_percent);
    for (uint32_t i = 0; i < size; ++i) {
      uint32_t x = static_cast<uint32_t>(rnd_engine());
      table_.Insert({3 * i, x, random_opt_vect[i]});
    }
  }
  StringPool pool_;
  RandomTable table_;
};

static void BM_FilterRandom(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  uint32_t not_null_percent = static_cast<uint32_t>(state.range(2));

  SizedRandomTable table(size, not_null_percent);
  Constraint c(table.table_.nums().ge(10000));
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterRandom)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{1000, 10000, static_cast<long>(1e6)},
                   /*not_null_percent=*/{80}})
    ->UseManualTime();

static void BM_FilterRandomNullable(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  uint32_t not_null_percent = static_cast<uint32_t>(state.range(2));

  SizedRandomTable table(size, not_null_percent);
  Constraint c(table.table_.nums_nullable().ge(10000));
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterRandomNullable)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{100, 1000, 10000, static_cast<long>(1e6)},
                   /*not_null_percent=*/{95, 5}})
    ->UseManualTime();

static void BM_FilterRandomNullableIsNotNull(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  uint32_t not_null_percent = static_cast<uint32_t>(state.range(2));

  SizedRandomTable table(size, not_null_percent);
  Constraint c(table.table_.nums_nullable().is_not_null());
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterRandomNullableIsNotNull)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{1000, 10000, static_cast<long>(1e6)},
                   /*not_null_percent=*/{95, 5}})
    ->UseManualTime();

static void BM_FilterRandomNullableIsNull(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  uint32_t not_null_percent = static_cast<uint32_t>(state.range(2));

  SizedRandomTable table(size, not_null_percent);
  Constraint c(table.table_.nums_nullable().is_null());
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterRandomNullableIsNull)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{100, 1000, 10000, static_cast<long>(1e6)},
                   /*not_null_percent=*/{95, 5}})
    ->UseManualTime();

BENCHMARK(BM_FilterRandomNullableIsNotNull)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{1000, 10000, static_cast<long>(1e6)},
                   /*not_null_percent=*/{95, 5}})
    ->UseManualTime();

static void BM_FilterRandomSorted(benchmark::State& state) {
  uint32_t size = static_cast<uint32_t>(state.range(1));
  uint32_t not_null_percent = static_cast<uint32_t>(state.range(2));

  SizedRandomTable table(size, not_null_percent);
  Constraint c(table.table_.nums_sorted().ge(100));
  const Column& col = table.table_.GetColumn(c.col_idx);

  if (state.range(0) == FilteringVersion::V2) {
    BenchmarkForV2(state, col, c, size);
  } else {
    BenchmarkForV1(state, col, c, size);
  }
}

BENCHMARK(BM_FilterRandomSorted)
    ->ArgsProduct({{FilteringVersion::V1, FilteringVersion::V2},
                   /*size=*/{100, 1000, 10000, static_cast<long>(1e6)},
                   /*not_null_percent=*/{95, 5}})
    ->UseManualTime();

}  // namespace
