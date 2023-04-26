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

#ifndef SRC_TRACE_PROCESSOR_DB_FILTERING_H_
#define SRC_TRACE_PROCESSOR_DB_FILTERING_H_

#include <variant>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/comparators.h"
#include "src/trace_processor/db/filters.h"
#include "src/trace_processor/db/numeric_comparators.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

inline base::Status FilterColumn(const Column& column,
                                 FilterOp op,
                                 SqlValue val,
                                 RowMap& rm) {
  // Comparator is related only to column type and doesn't change on sorted
  // state of column or its nullability.
  base::StatusOr<std::unique_ptr<ContiguousComparator>> comparator =
      DecideComparator(column, val, op);

  if (!comparator.ok())
    return comparator.status();

  base::StatusOr<std::unique_ptr<ColumnPropertySieve>> filter =
      DecideFilter(column, val, op);

  if (!filter.ok())
    return filter.status();

  (*filter.value())(rm, *comparator.value());
  return base::OkStatus();
}

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_FILTERING_H_
