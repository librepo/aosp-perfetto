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

#include <variant>

#include "src/trace_processor/tables/comparators.h"

#include "src/trace_processor/tables/numeric_comparators.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

ContiguousComparator::~ContiguousComparator() = default;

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
std::unique_ptr<ContiguousComparator> FetchComparator(const Column& column,
                                                      SqlValue val,
                                                      FilterOp op) {
  if (val.is_null())
    return std::unique_ptr<ContiguousComparator>();
  if (!IsColumnTypeNumeric(column.col_type()))
    PERFETTO_FATAL("Only numeric comparator is implemented");

  std::unique_ptr<ContiguousComparator> comparator;
  comparator.reset(new NumericComparator(column, val, op));
  return comparator;
}

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto
