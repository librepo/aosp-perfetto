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
#include "src/trace_processor/db/overlays/column_overlay.h"
#include "src/trace_processor/db/storage.h"

namespace perfetto {
namespace trace_processor {

// Responsible for executing filtering/sorting operations on a single Table.
class QueryExecutor {
 public:
  RowMap Query(const std::vector<Constraint>& cs,
               const std::vector<Order>& ob) {
    RowMap rm(0, row_count_);
    for (const auto& c : cs) {
      FilterColumn(c, overlays_and_storage_[c.col_idx], &rm);
    }
    return rm;
  }

  static RowMap FilterLegacy(const Table*, const std::vector<Constraint>&);

  static RowMap SortLegacy(const Table*, const std::vector<Order>&);

 private:
  static constexpr uint32_t kMaxOverlayCount = 8;
  struct SimpleColumn {
    base::SmallVector<const column::StorageOverlay*, kMaxOverlayCount> overlays;
    const column::Storage* storage;
  };

  void FilterColumn(const Constraint& c, const SimpleColumn& col, RowMap* rm) {
    // TODO(lalitm): we should align these to word boundaries.
    RowMap::Range bounds(rm->Get(0), rm->Get(rm->size() - 1) + 1);
    base::SmallVector<RowMap::Range, kMaxOverlayCount> overlay_bounds;
    for (const auto& overlay : col.overlays) {
      bounds = overlay->TranslateBoundedDown(bounds);
      overlay_bounds.emplace_back(bounds);
    }

    // TODO(lalitm): multiply by the number of rows.
    // TODO(lalitm): we could consider implement proper handling of cost
    // estimation here using shortest-path computation. For now, just compare
    // all bounded vs all indexed.
    uint32_t bounded_cost = 0;
    uint32_t indexed_cost = 0;
    for (const auto& overlay : col.overlays) {
      auto estimate = overlay->EstimateTranslationCost();
      bounded_cost += estimate.translate_bounded_up_cost_per_row;
      indexed_cost += estimate.translate_indexed_cost_per_row;
    }

    if (bounded_cost <= indexed_cost) {
      BitVector bounded_res = col.storage->LinearSearch(c.op, c.value, bounds);
      for (uint32_t i = 0; i < col.overlays.size(); ++i) {
        uint32_t rev_i = static_cast<uint32_t>(col.overlays.size()) - 1 - i;
        col.overlays[rev_i]->TranslateBoundedUp(overlay_bounds[rev_i],
                                                &bounded_res);
      }
      rm->Intersect(RowMap(std::move(bounded_res)));
      return;
    }

    std::vector<uint32_t> indexed_down_translation(rm->size());
    for (auto it = rm->IterateRows(); it; it.Next()) {
      indexed_down_translation[it.row()] = it.index();
    }

    std::vector<uint32_t> indexed_up_translation(rm->size());
    std::iota(indexed_up_translation.begin(), indexed_up_translation.end(), 0);

    for (const auto& overlay : col.overlays) {
      overlay->TranslateIndexed(&indexed_down_translation,
                                &indexed_up_translation);
    }
    PERFETTO_DCHECK(indexed_down_translation.size() ==
                    indexed_up_translation.size());

    uint32_t down_row_count =
        static_cast<uint32_t>(indexed_down_translation.size());
    BitVector res = col.storage->IndexSearch(
        c.op, c.value, indexed_down_translation.data(), down_row_count);

    *rm = RowMap(std::move(indexed_up_translation));
    rm->Intersect(RowMap(std::move(res)));
  }

  explicit QueryExecutor(const std::vector<SimpleColumn>&, uint32_t row_count);

  std::vector<SimpleColumn> overlays_and_storage_;
  uint32_t row_count_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_QUERY_EXECUTOR_H_
