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

#ifndef SRC_TRACE_PROCESSOR_TABLES_FILTERING_V2_H_
#define SRC_TRACE_PROCESSOR_TABLES_FILTERING_V2_H_

#include <variant>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/tables/comparators.h"
#include "src/trace_processor/tables/filters.h"
#include "src/trace_processor/tables/numeric_comparators.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

inline base::Status FilterInto(const Column& column,
                               FilterOp op,
                               SqlValue val,
                               RowMap& rm) {
  // Comparator is related only to column type and doesn't change on sorted
  // state of column or its nullability.
  std::unique_ptr<ContiguousComparator> comparator =
      FetchComparator(column, val, op);

  base::StatusOr<std::unique_ptr<Filter>> filter_status =
      FetchFilter(column, val, op, std::move(comparator));

  if (!filter_status.ok())
    return filter_status.status();
  std::unique_ptr<Filter> filter = std::move(*filter_status);

  (*filter)(rm);
  return base::OkStatus();
}

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_FILTERING_V2_H_
