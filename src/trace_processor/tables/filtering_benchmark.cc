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

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/base/test/utils.h"

#include <benchmark/benchmark.h>
#include "src/trace_processor/tables/filtering_v2.h"
#include "src/trace_processor/tables/slice_tables.h"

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

RowMap FilterV1(SliceTable& table, Constraint c, uint32_t size) {
  RowMap rm(0, size);
  table.GetColumn(c.col_idx).FilterInto(c.op, c.value, &rm);
  return rm;
}

RowMap FilterV2(SliceTable& table, Constraint c, uint32_t size) {
  RowMap rm(0, size);
  perfetto::trace_processor::filter_v2::Filter_v2(table.GetColumn(c.col_idx),
                                                  c.op, c.value, rm);
  return rm;
}

template <class... Args>
static void BM_FilterGEMedianTs(benchmark::State& state, Args&&... args) {
  auto args_tuple = std::make_tuple(std::move(args)...);
  uint32_t size = static_cast<uint32_t>(std::get<0>(args_tuple));
  bool v2 = std::get<1>(args_tuple);
  SizedTable table(size);

  auto durs = table.table_.dur().ToVectorForTesting();
  auto median_dur = durs[0];
  Constraint c(table.table_.dur().ge(median_dur));

  if (v2) {
    for (auto _ : state) {
      benchmark::DoNotOptimize(FilterV2(table.table_, c, size));
    }
  } else {
    for (auto _ : state) {
      benchmark::DoNotOptimize(FilterV1(table.table_, c, size));
    }
  }
}

BENCHMARK_CAPTURE(BM_FilterGEMedianTs, v1 - 100 rows, 100, /*v2=*/false);
BENCHMARK_CAPTURE(BM_FilterGEMedianTs, v2 - 100 rows, 100, /*v2=*/true);

BENCHMARK_CAPTURE(BM_FilterGEMedianTs, v1 - 1000 rows, 1000, /*v2=*/false);
BENCHMARK_CAPTURE(BM_FilterGEMedianTs, v2 - 1000 rows, 1000, /*v2=*/true);

BENCHMARK_CAPTURE(BM_FilterGEMedianTs, v1 - 10 000 rows, 10000, /*v2=*/false);
BENCHMARK_CAPTURE(BM_FilterGEMedianTs, v2 - 10 000 rows, 10000, /*v2=*/true);

}  // namespace
