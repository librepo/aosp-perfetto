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

#ifndef SRC_TRACE_PROCESSOR_DB_COMPARATORS_H_
#define SRC_TRACE_PROCESSOR_DB_COMPARATORS_H_

#include <variant>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

// Implementations of this class are used for comparison of contiguous data in
// memory (i.e. stored in a std::vector) with one value and one operation, for
// example "greater than 3 as uint32_t". Each sub-class should cover different
// type of data, for example numeric, strings or ids.

class ContiguousComparator {
 public:
  virtual ~ContiguousComparator();

  // Efficiently compares series of |num_elements| of data from |data_start| to
  // comparator value and appends results to BitVector::Builder. Should be used
  // on as much data as possible.
  virtual void FastSeriesComparison(const void* data_start,
                                    uint32_t num_elements,
                                    BitVector::Builder&) const = 0;

  // Inefficiently compares series of |num_elements| of data from |data_start|
  // to comparator value and appends results to BitVector::Builder. Should be
  // avoided if possible, with `FastSeriesComparison` used instead.
  virtual void SlowSeriesComparison(const void* data_start,
                                    uint32_t num_elements,
                                    BitVector::Builder&) const = 0;

  // Compares sorted (asc) series of |num_elements| of data from |data_start| to
  // comparator value. Should be used where possible.
  virtual void SortedSeriesComparison(const void* data_start,
                                      uint32_t num_elements,
                                      RowMap&) const = 0;

  void IsNullSeriesComparison(RowMap& rm) const { rm.Clear(); }
  void IsNotNullSeriesComparison(RowMap&) const { return; }
  void IsNullForNullableSeriesComparison(RowMap& rm,
                                         const BitVector& data_bv) const {
    rm.Intersect(RowMap(data_bv.Not()));
  }
  void IsNotNullForNullableSeriesComparison(RowMap& rm,
                                            const BitVector& data_bv) const {
    rm.Intersect(RowMap(data_bv.Copy()));
  }
};

// Implements logic for fetching proper comparator based on constraint values.
base::StatusOr<std::unique_ptr<ContiguousComparator>>
DecideComparator(const Column& column, SqlValue val, FilterOp op);

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_COMPARATORS_H_
