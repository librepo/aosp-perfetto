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

#include "src/trace_processor/db/overlays/null_overlay.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"

namespace perfetto {
namespace trace_processor {
namespace column {

RowMap::Range NullOverlay::TranslateBoundedDown(RowMap::Range range) const {
  RowMap::Range out;
  out.start = null_bv_->CountSetBits(range.start);
  out.end = null_bv_->CountSetBits(range.end);
  return out;
}

void NullOverlay::TranslateBoundedUp(RowMap::Range range, BitVector* bv) const {
  // TODO(mayzner): this logic is not correct for kIsNull/kIsNotNull. Make use
  // of null_op to add logic for these other conditions.
  BitVector res = null_bv_->IntersectRange(range.start, range.end);
  res.UpdateSetBits(*bv);
  *bv = std::move(res);
}

void NullOverlay::TranslateIndexed(
    std::vector<uint32_t>* down_translation,
    std::vector<uint32_t>* up_translation) const {
  if (down_translation->empty()) {
    return;
  }

  // TODO(mayzner): check if this can be made more efficient (probably yes but
  // worth verfying.
  uint32_t* d_ptr = &*down_translation->begin();
  up_translation->erase(
      std::remove_if(
          up_translation->begin(), up_translation->end(),
          [this, &d_ptr](uint32_t) { return null_bv_->IsSet(*(d_ptr++)); }),
      up_translation->end());
  down_translation->erase(
      std::remove_if(down_translation->begin(), down_translation->end(),
                     [this](uint32_t d) { return null_bv_->IsSet(d); }),
      up_translation->end());
  for (uint32_t& d : *down_translation) {
    d = null_bv_->CountSetBits(d);
  }
}

StorageOverlay::TranslationCost NullOverlay::EstimateTranslationCost() const {
  StorageOverlay::TranslationCost cost;
  // TODO(mayzner): fill this with the cost of IntersectRange + UpdateSetBits.
  cost.translate_bounded_up_cost_per_row = 40;
  // TODO(mayzner): fill this with the cost of IndexOfNthSet.
  cost.translate_indexed_cost_per_row = 60;
  return cost;
}

}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto
