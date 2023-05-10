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

#include "src/trace_processor/db/null_overlay.h"

#include "src/trace_processor/db/storage_variants.h"

namespace perfetto {
namespace trace_processor {
namespace column {

void NullOverlay::Filter(FilterOp op, SqlValue sql_val, RowMap& rm) {
  if (op == FilterOp::kIsNull) {
    rm.Intersect(RowMap(null_bv_->Not()));
    return;
  }
  if (op == FilterOp::kIsNotNull) {
    rm.Intersect(RowMap(null_bv_->Copy()));
    return;
  }

  // Row map for filtered data, not the size of whole column.
  RowMap filtered_data_rm(0, null_bv_->CountSetBits());
  inner_->Filter(op, sql_val, filtered_data_rm);

  // Select only rows that were not filtered out from null BitVector and
  // intersect it with RowMap&.
  rm.Intersect(RowMap(null_bv_->Copy()).SelectRows(filtered_data_rm));
}

void NullOverlay::Sort(std::vector<uint32_t>& out) {
  uint32_t count_set_bits = null_bv_->CountSetBits();

  std::vector<uint32_t> non_null_out_elements(count_set_bits);
  std::vector<uint32_t> storage_to_out(count_set_bits);

  // Saving the map from `out` index to `storage` index gives us free `IsSet()`
  // function, which would be very expensive otherwise.
  for (auto it = null_bv_->IterateSetBits(); it; it.Next()) {
    storage_to_out[it.ordinal()] = it.index();
  }

  auto non_null_it = non_null_out_elements.begin();
  auto null_it = out.begin();

  // Sort elements into null and non null
  for (uint32_t out_idx : out) {
    auto out_idx_iter =
        std::lower_bound(storage_to_out.begin(), storage_to_out.end(), out_idx);
    if (out_idx_iter != storage_to_out.end() && !(out_idx < *out_idx_iter)) {
      *non_null_it = static_cast<uint32_t>(
          std::distance(storage_to_out.begin(), out_idx_iter));
      non_null_it++;
    } else {
      *null_it = out_idx;
      null_it++;
    }
  }

  // Sort storage
  inner_->Sort(non_null_out_elements);
  for (uint32_t i = 0; i < non_null_out_elements.size(); ++i) {
    non_null_out_elements[i] = storage_to_out[non_null_out_elements[i]];
  }

  std::copy(
      non_null_out_elements.begin(), non_null_out_elements.end(),
      out.begin() + static_cast<uint32_t>(null_bv_->size() - count_set_bits));
}
}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto
