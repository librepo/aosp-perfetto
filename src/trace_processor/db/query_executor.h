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
#ifndef SRC_TRACE_PROCESSOR_DB_QUERY_EXECUTOR_H_
#define SRC_TRACE_PROCESSOR_DB_QUERY_EXECUTOR_H_

#include <array>
#include <numeric>
#include <vector>

#include "perfetto/ext/base/small_vector.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/overlays/storage_overlay.h"
#include "src/trace_processor/db/overlays/types.h"
#include "src/trace_processor/db/storage/storage.h"

namespace perfetto {
namespace trace_processor {

// Responsible for executing filtering/sorting operations on a single Table.
class QueryExecutor {
 public:
  static constexpr uint32_t kMaxOverlayCount = 8;

  // Overlay-based definition of the column.
  struct SimpleColumn {
    base::SmallVector<const overlays::StorageOverlay*, kMaxOverlayCount>
        overlays;
    const storage::Storage* storage;
  };

  QueryExecutor(const std::vector<SimpleColumn>& columns, uint32_t row_count)
      : columns_(columns), row_count_(row_count) {}

  // Apply all the constraints on the data and return the filtered RowMap.
  RowMap Query(const std::vector<Constraint>& cs) {
    RowMap rm(0, row_count_);
    for (const auto& c : cs) {
      FilterColumn(c, columns_[c.col_idx], &rm);
    }
    return rm;
  }

  static RowMap FilterLegacy(const Table*, const std::vector<Constraint>&);

  static RowMap SortLegacy(const Table*, const std::vector<Order>&);

  static RowMap FilterColumnWithBoundsForTesting(const Constraint& c,
                                                 const SimpleColumn& col,
                                                 RowMap* rm) {
    return FilterColumnWithBounds(c, col, rm);
  }

  static RowMap FilterColumnWithIndexForTesting(const Constraint& c,
                                                const SimpleColumn& col,
                                                RowMap* rm) {
    return FilterColumnWithIndex(c, col, rm);
  }

 private:
  static void FilterColumn(const Constraint&, const SimpleColumn&, RowMap*);
  static RowMap FilterColumnWithBounds(const Constraint&,
                                       const SimpleColumn&,
                                       RowMap*);
  static RowMap FilterColumnWithIndex(const Constraint&,
                                      const SimpleColumn&,
                                      RowMap*);

  std::vector<SimpleColumn> columns_;
  uint32_t row_count_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_QUERY_EXECUTOR_H_
