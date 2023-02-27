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
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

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
    if (column.IsNullable()) {
      base::StatusOr<NullableDataBounds> data_bounds =
          NullableDataBounds::GetForNull(column);
      filter.reset(new NullNullableFilter(data_bounds->bit_vector.size(), op,
                                          data_bounds->bit_vector));
      return filter;
    }
    base::StatusOr<DataBounds> data_bounds = DataBounds::GetForNull(column);
    filter.reset(new NullNonNullableFilter(data_bounds->size, op));
    return filter;
  }

  // Nullable columns
  if (column.IsNullable()) {
    base::StatusOr<NullableDataBounds> data_bounds =
        NullableDataBounds::Get(column, val);
    if (!data_bounds.ok())
      return data_bounds.status();
    filter.reset(new NullableLinearFilter(data_bounds.value(), val, column,
                                          std::move(comparator)));
    return filter;
  }

  // Non nullable columns
  base::StatusOr<DataBounds> data_bounds = DataBounds::Get(column, val);
  if (!data_bounds.ok())
    return data_bounds.status();

  filter.reset(new LinearFilter(data_bounds.value(), val, column,
                                std::move(comparator)));

  return filter;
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

inline void Filter_v2(const Column& col,
                      FilterOp op,
                      SqlValue val,
                      RowMap& rm) {
  PERFETTO_CHECK(!col.IsSorted());
  FilterInto(col, op, val, rm);
}

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_FILTERING_V2_H_
