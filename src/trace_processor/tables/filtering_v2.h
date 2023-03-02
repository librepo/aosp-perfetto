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
namespace filter_v2 {

inline bool IsColumnTypeNumeric(ColumnType type) {
  switch (type) {
    case ColumnType::kInt32:
    case ColumnType::kUint32:
    case ColumnType::kInt64:
    case ColumnType::kDouble:
      return true;
    case ColumnType::kString:
    case ColumnType::kId:
    case ColumnType::kDummy:
      return false;
  }
}

inline std::unique_ptr<SerialComparator> FetchComparator(const Column& column,
                                                         SqlValue val,
                                                         FilterOp op) {
  if (val.is_null())
    return std::unique_ptr<SerialComparator>();
  if (!IsColumnTypeNumeric(column.col_type()))
    PERFETTO_FATAL("Only numeric comparator is implemented");

  std::unique_ptr<SerialComparator> comparator;
  comparator.reset(new NumericComparator(column, val, op));
  return comparator;
}

inline base::StatusOr<std::unique_ptr<Filter>> FetchFilter(
    const Column& column,
    SqlValue val,
    FilterOp op,
    std::unique_ptr<SerialComparator> comparator) {
  std::unique_ptr<Filter> filter;
  // For comparing with NULL we need to use separate comparators.
  if (val.is_null()) {
    if (column.IsNullable())
      return NullNullableFilter::GetUnique(column, op);

    return NullNonNullableFilter::GetUnique(column, op);
  }

  // Filters for sorted columns.
  if (column.IsSorted()) {
    if (column.IsNullable())
      PERFETTO_ELOG("TODO: Not implemented");
    return SortedFilter::GetUnique(val, column, std::move(comparator));
  }

  // Filters for nullable columns.
  if (column.IsNullable())
    return NullableLinearFilter::GetUnique(val, column, std::move(comparator));

  // Filter for nonnullable columns.
  return LinearFilter::GetUnique(val, column, std::move(comparator));
}

inline base::Status FilterInto(const Column& column,
                               FilterOp op,
                               SqlValue val,
                               RowMap& rm) {
  // Comparator is related only to column type and doesn't change on sorted
  // state of column or its nullability.
  std::unique_ptr<SerialComparator> comparator =
      FetchComparator(column, val, op);

  base::StatusOr<std::unique_ptr<Filter>> filter_status =
      FetchFilter(column, val, op, std::move(comparator));

  if (!filter_status.ok())
    return filter_status.status();
  std::unique_ptr<Filter> filter = std::move(*filter_status);

  (*filter)(rm);
  return base::OkStatus();
}

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_FILTERING_V2_H_
