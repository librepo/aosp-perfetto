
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

#ifndef SRC_TRACE_PROCESSOR_DB_SORTING_OVERLAY_H_
#define SRC_TRACE_PROCESSOR_DB_SORTING_OVERLAY_H_

#include <variant>
#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/storage.h"
#include "src/trace_processor/db/storage_overlay.h"

namespace perfetto {
namespace trace_processor {
namespace column {

class SortingOverlay : public StorageOverlay {
 public:
  SortingOverlay(const Storage&, StorageOverlay);
  base::Status Filter(FilterOp, SqlValue, RowMap&) override = 0;
  base::Status Sort() override = 0;

 private:
  const Storage& storage_;
  // Index vector of data sorted in ascending order.
  RowMap sorted_state_;
};
}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_SORTING_OVERLAY_H_
