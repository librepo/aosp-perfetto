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

#include "src/trace_processor/db/overlays/arrangement_overlay.h"
#include <iterator>
#include "perfetto/ext/base/flat_hash_map.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/db/overlays/types.h"

namespace perfetto {
namespace trace_processor {
namespace overlays {

using Range = RowMap::Range;

StorageRange ArrangementOverlay::MapToStorageRange(TableRange t_range) const {
  PERFETTO_CHECK(t_range.range.end <= arrangement_->size());

  uint32_t min = *std::min_element(arrangement_->begin() + t_range.range.start,
                                   arrangement_->begin() + t_range.range.end);
  uint32_t max = *std::max_element(arrangement_->begin() + t_range.range.start,
                                   arrangement_->begin() + t_range.range.end);

  return StorageRange{Range(min, max + 1)};
}

TableBitVector ArrangementOverlay::MapToTableBitVector(StorageBitVector s_bv,
                                                       OverlayOp) const {
  BitVector ret(static_cast<uint32_t>(arrangement_->size()), false);
  for (uint32_t i = 0; i < arrangement_->size(); ++i) {
    if (s_bv.bv.IsSet(arrangement_->at(i)))
      ret.Set(i);
  }
  return TableBitVector{std::move(ret)};
}

BitVector ArrangementOverlay::IsStorageLookupRequired(
    OverlayOp,
    const TableIndexVector& t_iv) const {
  return BitVector(t_iv.size(), true);
}

StorageIndexVector ArrangementOverlay::MapToStorageIndexVector(
    TableIndexVector t_iv) const {
  std::vector<uint32_t> ret;
  for (const auto& i : t_iv.indices) {
    ret.push_back(arrangement_->at(i));
  }
  return StorageIndexVector{ret};
}

BitVector ArrangementOverlay::IndexSearch(OverlayOp,
                                          const TableIndexVector&) const {
  PERFETTO_FATAL("IndexSearch should not be called inside ArrangementOverlay");
}

CostEstimatePerRow ArrangementOverlay::EstimateCostPerRow(OverlayOp) const {
  CostEstimatePerRow estimate;
  // Cost of std::min and std::max
  estimate.to_storage_range = 20;
  // Free
  estimate.to_table_bit_vector = 0;
  // Cost of creating trivial vector of 1s
  estimate.is_storage_search_required = 0;
  // Cost of a lookup inside |arrangement_|
  estimate.map_to_storage_index_vector = 10;
  // Shouldn't be called
  estimate.index_search = 0;

  return estimate;
  CostEstimatePerRow estimate;
  // Cost of two |IndexOfNthSet|
  estimate.to_storage_range = 20;
  // Cost of iterating over all selected bits and calling |IsSet| each time (and
  // |Set| if true)
  estimate.to_table_bit_vector = 100;
  // Cost of creating trivial vector of 1s
  estimate.is_storage_search_required = 0;
  // Cost of |IndexOfNthSet| for each row
  estimate.map_to_storage_index_vector = 10;
  // Shouldn't be called
  estimate.index_search = 0;

  return estimate;
}

}  // namespace overlays
}  // namespace trace_processor
}  // namespace perfetto
