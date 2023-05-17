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

#ifndef SRC_TRACE_PROCESSOR_DB_ROW_ORDER_OVERLAY_H_
#define SRC_TRACE_PROCESSOR_DB_ROW_ORDER_OVERLAY_H_

#include <variant>
#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/column_overlay.h"
#include "src/trace_processor/db/storage.h"

namespace perfetto {
namespace trace_processor {
namespace column {

// Overlay responsible for operations related to reordering the rows in the
// table. All overlays between this and storage have storage order, while
// everything above will use new order. This overlay is responsible for
// translating two orders.
class RowOrderOverlay : public ColumnOverlay {
 public:
  explicit RowOrderOverlay(std::unique_ptr<ColumnOverlay> inner,
                           std::vector<uint32_t>* order,
                           bool sorted = false)
      : inner_(std::move(inner)), rows_to_storage_(order), sorted_(sorted) {}

  void Filter(FilterOp, SqlValue, RowMap&) const override;

  std::optional<Range> FilterSortedOrder(FilterOp,
                                         SqlValue,
                                         uint32_t*) const override {
    PERFETTO_FATAL(
        "FilterSortedOrder should never be called by RowOrderOverlay.");
  }

  // TODO(mayzner): Implement.
  void StableSort(uint32_t*, uint32_t) const override {}

 private:
  std::unique_ptr<ColumnOverlay> inner_;

  // Vector holding new order, translates from rows to storage. For example, for
  // `rows_to_storage[2] = 3` we know that value under 2 in all above overlays
  // we fetch the value under 3 in below overlays.
  std::vector<uint32_t>* rows_to_storage_;

  bool sorted_ = false;
};
}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_ROW_ORDER_OVERLAY_H_
