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

#ifndef SRC_TRACE_PROCESSOR_TABLES_FILTERS_H_
#define SRC_TRACE_PROCESSOR_TABLES_FILTERS_H_

#include <variant>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/tables/comparators.h"
#include "src/trace_processor/tables/numeric_comparators.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

// Implementations of this class are specialised for filtering data of specific
// columns: sorted - unsorted, nullable - nonnullable and comparison with NULL
// (operations IS NULL and IS NOT NULL).
class Filter {
 public:
  virtual ~Filter();
  virtual void operator()(RowMap&) = 0;
};

base::StatusOr<std::unique_ptr<Filter>> FetchFilter(
    const Column& column,
    SqlValue val,
    FilterOp op,
    std::unique_ptr<ContiguousComparator> comparator);

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_FILTERS_H_
