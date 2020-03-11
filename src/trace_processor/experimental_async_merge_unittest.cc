/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/trace_processor/experimental_async_merge.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

tables::SliceTable::Row SliceRow(int64_t ts, uint32_t track_id) {
  tables::SliceTable::Row row;
  row.ts = ts;
  row.track_id = tables::TrackTable::Id{track_id};
  return row;
}

TEST(ExperimentalAsyncMergeTest, Simple) {
  StringPool pool;
  tables::SliceTable table(&pool, nullptr);

  table.Insert(SliceRow(1, 1));

  auto col = ExperimentalAsyncMerge::ComputeLayoutDepthColumn(table);
  ASSERT_EQ(col.size(), table.row_count());
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto

