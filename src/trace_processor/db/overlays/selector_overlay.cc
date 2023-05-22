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

#include "src/trace_processor/db/overlays/selector_overlay.h"
#include "src/trace_processor/containers/row_map.h"

namespace perfetto {
namespace trace_processor {
namespace overlays {

using TableRange = SelectorOverlay::TableRange;
using StorageRange = SelectorOverlay::StorageRange;
using TableBitVector = SelectorOverlay::TableBitVector;
using StorageBitVector = SelectorOverlay::StorageBitVector;
using TableIndexVector = SelectorOverlay::TableIndexVector;
using StorageIndexVector = SelectorOverlay::StorageIndexVector;

StorageRange SelectorOverlay::MapToStorageRange(TableRange r) const {
  if (r.range.size() == 0) {
    return StorageRange{r.range};
  }
  RowMap::Range out;
  out.start = selector_bv_->IndexOfNthSet(r.range.start);
  out.end = selector_bv_->IndexOfNthSet(r.range.end - 1) + 1;
  return StorageRange{out};
}

void SelectorOverlay::TranslateBoundedUp(RowMap::Range range,
                                         BitVector* bv) const {
  *bv = selector_bv_->IntersectAlignedOffset(*bv, range.start);
}

void SelectorOverlay::TranslateIndexed(std::vector<uint32_t>* down_translation,
                                       std::vector<uint32_t>*) const {
  for (uint32_t& i : *down_translation) {
    i = selector_bv_->IndexOfNthSet(i);
  }
  // No need to change |up_translation| because the inverse mapping will not
  // change: we are selecting the same logical rows in the same order.
}

SelectorOverlay::TranslationCost SelectorOverlay::EstimateTranslationCost()
    const {
  SelectorOverlay::TranslationCost cost;
  // TODO(mayzner): fill this with the cost of IntersectAlignedOffset.
  cost.translate_bounded_up_cost_per_row = 5;
  // TODO(mayzner): fill this with the cost of IndexOfNthSet.
  cost.translate_indexed_cost_per_row = 30;
  return cost;
}

}  // namespace overlays
}  // namespace trace_processor
}  // namespace perfetto
