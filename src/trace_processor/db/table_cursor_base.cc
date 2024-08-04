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
 * limitations under the License.t
 */

#include "src/trace_processor/db/table_cursor_base.h"

#include <cstdint>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "src/trace_processor/db/column/types.h"
#include "src/trace_processor/db/table.h"

namespace perfetto::trace_processor {

TableCursorBase::TableCursorBase(const Table& table,
                                 Visitor& visitor,
                                 Query query)
    : pool_(table.string_pool()),
      table_(&table),
      visitor_(&visitor),
      query_(std::move(query)),
      try_id_search_(table.ShouldTryIdSearch(query_)),
      column_states_(table.columns().size()) {
  PERFETTO_CHECK(table.columns().size() < 64);

  // The below code sets up the "bytecode" for executing queries to minimise
  // any decision making which needs to be done in `Filter`. Instead we try to
  // do as much work here as possible. Specifically we compute here:
  //   1) Which columns are going to be used and the storage pointer for them.
  //   2) If the column is nullable, which offset we need to copy from and
  //      flatten.
  //   3) If the column has an overlay, how we should flatten/copy to minimise
  //      the number of "expensive operations" we need to do.
  std::vector<OverlayState> overlay_state(table.overlay_layers_.size());
  for (uint32_t cidx = 0; cidx < table.columns().size(); ++cidx) {
    if (!query_.IsColumnUsed(cidx)) {
      continue;
    }
    auto& cstate = column_states_[cidx];
    cstate.ptr = table.storage_layers_[cidx]->GetStoragePtr();

    uint32_t oidx = table.columns_[cidx].overlay_index();
    bool has_overlay = table.overlay_layers_[oidx] != nullptr;
    bool has_null = table.null_layers_[cidx] != nullptr;

    auto& ostate = overlay_state[oidx];
    if (has_null) {
      cstate.offset = raw_indices_per_row_++;
      if (has_overlay) {
        if (ostate.flatten_idx.has_value()) {
          copies_.emplace_back(IndicesCopy{*ostate.flatten_idx, cstate.offset});
        } else {
          ostate.flatten_idx = cstate.offset;
          overlays_.emplace_back(OverlayFlatten{oidx, cstate.offset});
        }
      }
      nulls_.emplace_back(NullFlatten{cidx, cstate.offset});
    } else if (has_overlay) {
      if (ostate.final_idx.has_value()) {
        cstate.offset = *ostate.final_idx;
      } else if (ostate.flatten_idx.has_value()) {
        cstate.offset = raw_indices_per_row_++;
        ostate.final_idx = cstate.offset;
        copies_.emplace_back(IndicesCopy{*ostate.flatten_idx, cstate.offset});
      } else {
        cstate.offset = raw_indices_per_row_++;
        ostate.flatten_idx = cstate.offset;
        ostate.final_idx = cstate.offset;
        overlays_.emplace_back(OverlayFlatten{oidx, cstate.offset});
      }
    }
  }
}

}  // namespace perfetto::trace_processor
