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

#include "src/trace_processor/storage/trace_storage.h"

#include <benchmark/benchmark.h>

namespace {

using namespace perfetto;
using perfetto::trace_processor::StringPool;
using perfetto::trace_processor::tables::SliceTable;
using perfetto::trace_processor::tables::ThreadTrackTable;

std::vector<std::string> SplitCSVLine(const std::string& line) {
  std::vector<std::string> output;
  size_t start = 0;
  size_t next;

  while (start <= line.size()) {
    next = line.find(',', start);
    if (next == std::string::npos) {
      output.emplace_back(&line[start], line.size());
      break;
    }

    // Handling strings
    if (line[start] == '"') {
      next = line.find('"', start + 1);
      output.emplace_back(&line[start], next + 1 - start);
      start = next + 2;
      continue;
    }

    if (next == start) {
      output.emplace_back("");
    } else {
      output.emplace_back(&line[start], next - start);
    }
    start = next + 1;
  }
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

void PopulateTable(SliceTable& table, int64_t size) {
  auto rows = LoadRowsFromCSV();
  PERFETTO_CHECK(size < static_cast<int64_t>(rows.size()));
  for (uint32_t i = 0; i < size; ++i) {
    table.Insert(rows[i]);
  }
}

template <class... Args>
static void BM_FilterGEMedianTs(benchmark::State& state, Args&&... args) {
  auto args_tuple = std::make_tuple(std::move(args)...);
  int64_t size = std::get<0>(args_tuple);
  StringPool pool;
  SliceTable table(&pool, nullptr);
  PopulateTable(table, size);

  auto timestamps = table.ts().ToVectorForTesting();
  auto median_ts = timestamps[timestamps.size() / 2];
  for (auto _ : state) {
    benchmark::DoNotOptimize(table.Filter({table.ts().ge(median_ts)}));
  }
}

BENCHMARK_CAPTURE(BM_FilterGEMedianTs, small, 10);
BENCHMARK_CAPTURE(BM_FilterGEMedianTs, medium, 1000);
BENCHMARK_CAPTURE(BM_FilterGEMedianTs, big, 20000);
}  // namespace
