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

#include <array>
#include <numeric>
#include <vector>

#include "src/trace_processor/db/query_executor.h"

namespace perfetto {
namespace trace_processor {

namespace {

struct IdxMatchedWithGlobal {
  std::vector<uint32_t> current_;
  std::vector<uint32_t> global_;

  IdxMatchedWithGlobal() = default;
  IdxMatchedWithGlobal(std::vector<uint32_t> current,
                       std::vector<uint32_t> global)
      : current_(std::move(current)), global_(std::move(global)) {
    PERFETTO_CHECK(current_.size() == global_.size());
  }

  explicit IdxMatchedWithGlobal(std::vector<uint32_t> indices)
      : IdxMatchedWithGlobal(indices, {indices.begin(), indices.end()}) {}

  void erase(uint32_t idx) {
    PERFETTO_DCHECK(idx < current_.size());
    current_.erase(current_.begin() + idx);
    global_.erase(global_.begin() + idx);
  }

  void push_back(std::pair<uint32_t, uint32_t> cur_and_global_idx) {
    current_.push_back(cur_and_global_idx.first);
    global_.push_back(cur_and_global_idx.second);
  }

  IdxMatchedWithGlobal partition(BitVector partition_nulls) {
    IdxMatchedWithGlobal ones_partition;
    std::vector<uint32_t> set_bits_idx;
    for (auto it = partition_nulls.IterateSetBits(); it; it.Next()) {
      uint32_t idx = it.index();
      set_bits_idx.push_back(idx);
      ones_partition.push_back({current_[idx], global_[idx]});
    }
    for (uint32_t i = 0; i < set_bits_idx.size(); ++i) {
      uint32_t rev_i = static_cast<uint32_t>(set_bits_idx.size()) - 1 - i;
      erase(set_bits_idx[rev_i]);
    }
    std::swap(*this, ones_partition);
    PERFETTO_DCHECK(this->current_.size() == partition_nulls.CountSetBits());
    PERFETTO_DCHECK(ones_partition.current_.size() ==
                    partition_nulls.size() - partition_nulls.CountSetBits());
    return ones_partition;
  }

  uint32_t filter_out(BitVector filter_nulls) {
    PERFETTO_CHECK(filter_nulls.size() == current_.size());
    IdxMatchedWithGlobal new_struct;
    uint32_t res = static_cast<uint32_t>(current_.size());
    for (auto it = filter_nulls.IterateSetBits(); it; it.Next()) {
      res -= 1;
      new_struct.push_back({current_[it.index()], global_[it.index()]});
    }
    *this = new_struct;
    return res;
  }
};
}  // namespace

using Range = RowMap::Range;
using OverlayOp = overlays::OverlayOp;
using StorageRange = overlays::StorageRange;
using TableRange = overlays::TableRange;
using Storage = storage::Storage;
using StorageOverlay = overlays::StorageOverlay;
using TableIndexVector = overlays::TableIndexVector;
using StorageIndexVector = overlays::StorageIndexVector;

void QueryExecutor::FilterColumn(const Constraint& c,
                                 const SimpleColumn& col,
                                 RowMap* rm) {
  uint32_t rm_first = rm->Get(0);
  uint32_t rm_last = rm->Get(rm->size() - 1);
  uint32_t range_size = rm_last - rm_first;
  // If the range is less than 50% full and size() < 1000, choose the index
  // algorithm.
  if (rm->size() < 1000 &&
      (static_cast<double>(rm->size()) / range_size < 0.5)) {
    *rm = FilterColumnWithIndex(c, col, rm);
    return;
  }
  rm->Intersect(FilterColumnWithBounds(c, col, rm));
}

RowMap QueryExecutor::FilterColumnWithBounds(const Constraint& c,
                                             const SimpleColumn& col,
                                             RowMap* rm) {
  // TODO(mayzner): we should align these to word boundaries.
  TableRange table_range{Range(rm->Get(0), rm->Get(rm->size() - 1) + 1)};
  base::SmallVector<Range, kMaxOverlayCount> overlay_bounds;

  for (const auto& overlay : col.overlays) {
    StorageRange storage_range = overlay->MapToStorageRange(table_range);
    overlay_bounds.emplace_back(storage_range.range);
    table_range = storage_range.toTableRange();
  }

  // Use linear search algorithm.
  overlays::StorageBitVector filtered_storage{
      col.storage->LinearSearch(c.op, c.value, table_range.range)};

  for (uint32_t i = 0; i < col.overlays.size(); ++i) {
    uint32_t rev_i = static_cast<uint32_t>(col.overlays.size()) - 1 - i;
    filtered_storage = col.overlays[rev_i]
                           ->MapToTableBitVector(std::move(filtered_storage))
                           .toStorageBitVector();
  }
  return RowMap(std::move(filtered_storage.bv));
}

RowMap QueryExecutor::FilterColumnWithIndex(const Constraint& c,
                                            const SimpleColumn& col,
                                            RowMap* rm) {
  // Create outmost TableIndexVector.
  std::vector<uint32_t> table_indices(rm->size());
  for (auto it = rm->IterateRows(); it; it.Next()) {
    table_indices[it.row()] = it.index();
  }

  // Datastructures for storing data across overlays.
  IdxMatchedWithGlobal to_be_filtered(table_indices);
  std::vector<uint32_t> matched_idx;
  uint32_t count_removed = 0;

  // Fetch the list of indices that require storage lookup and deal with all
  // of the indices that can be compared before it.
  OverlayOp op = overlays::toOverlayOp(c.op);
  for (auto overlay : col.overlays) {
    BitVector partition =
        overlay->IsStorageLookupRequired(op, {to_be_filtered.current_});

    if (partition.CountSetBits() == partition.size()) {
      to_be_filtered.current_ =
          overlay->MapToStorageIndexVector({to_be_filtered.current_}).indices;
      continue;
    }

    // Separate indices that don't require storage lookup. Those can be dealt
    // with in each pass.
    IdxMatchedWithGlobal non_storage =
        to_be_filtered.partition(std::move(partition));

    // Erase the values which don't match the constraint and add the
    // remainning ones to the result.
    BitVector matched_in_overlay =
        overlay->IndexSearch(op, {non_storage.current_});
    count_removed += non_storage.filter_out(std::move(matched_in_overlay));
    matched_idx.insert(matched_idx.end(), non_storage.global_.begin(),
                       non_storage.global_.end());

    // Update the current indices to the next storage overlay.
    to_be_filtered.current_ =
        overlay->MapToStorageIndexVector({to_be_filtered.current_}).indices;
  }

  BitVector matched_in_storage = col.storage->IndexSearch(
      c.op, c.value, to_be_filtered.current_.data(),
      static_cast<uint32_t>(to_be_filtered.current_.size()));
  count_removed += to_be_filtered.filter_out(std::move(matched_in_storage));
  matched_idx.insert(matched_idx.end(), to_be_filtered.global_.begin(),
                     to_be_filtered.global_.end());

  PERFETTO_CHECK(rm->size() == matched_idx.size() + count_removed);

  return RowMap(std::move(matched_idx));
}

}  // namespace trace_processor
}  // namespace perfetto
