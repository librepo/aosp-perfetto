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

#include "src/trace_processor/db/row_order_overlay.h"

#include "src/trace_processor/db/storage_variants.h"

namespace perfetto {
namespace trace_processor {
namespace column {

std::optional<RowMap::Range> RowOrderOverlay::FilterFromSortedIndexes(
    FilterOp op,
    SqlValue sql_val,
    uint32_t* order) const {
  return inner_->FilterFromSortedIndexes(op, sql_val, order);
}

void RowOrderOverlay::Filter(FilterOp op, SqlValue sql_val, RowMap& rm) const {
  if (sorted_) {
    std::optional<RowMap::Range> range =
        FilterFromSortedIndexes(op, sql_val, order_->data());
    if (!range) {
      rm.Clear();
      return;
    }
    rm.Intersect(RowMap(range->start, range->end));
    return;
  }

  // Filter data with storage order.
  RowMap storage_order_rm(0, rm.size());
  inner_->Filter(op, sql_val, storage_order_rm);

  // Convert storage order to global order. We use the fact that RowMap is
  // ordered, so we have to check for each index in order whether it is filled
  // in both RowMaps.
  std::vector<uint32_t> filtered_global_idx;
  for (auto it = rm.IterateRows(); it; it.Next()) {
    uint32_t storage_idx = order_->at(it.index());
    if (storage_order_rm.Contains(storage_idx))
      filtered_global_idx.push_back(it.index());
  }

  // Previous step intersected two RowMaps so now we only need to update |rm|
  // with intersection.
  rm = RowMap(std::move(filtered_global_idx));
};

}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto
