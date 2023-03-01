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
#include "src/trace_processor/tables/filtering_utils.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

// Implementations of this class are specialised for filtering data of specific
// columns: sorted - unsorted, nullable - nonnullable and comparison with NULL
// (operations IS NULL and IS NOT NULL).
class Filter {
 public:
  virtual ~Filter();
  virtual void operator()(RowMap&) = 0;
};

// Implementation of Filter for IS NULL and IS NOT NULL queries on non nullable
// columns.
class NullNonNullableFilter : public Filter {
 public:
  NullNonNullableFilter(uint32_t size, FilterOp op);
  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(const Column& column,
                                                           FilterOp op);
  void operator()(RowMap&) override;

 private:
  const uint32_t size_;
  const FilterOp op_;
};

// Implementation of Filter for IS NULL and IS NOT NULL queries on nullable
// columns.
class NullNullableFilter : public Filter {
 public:
  NullNullableFilter(uint32_t size, FilterOp op, const BitVector& bit_vector);

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(const Column& column,
                                                           FilterOp op);

  void operator()(RowMap&) override;

 private:
  const uint32_t size_;
  const FilterOp op_;
  const BitVector& bv_data;
};

// Implementation of Filter for non nullable sorted column.
class SortedFilter : public Filter {
 public:
  SortedFilter(const void* start,
               uint32_t size,
               SqlValue val,
               ColumnType type,
               std::unique_ptr<SerialComparator> comparator);

  SortedFilter(StorageDataBounds data_bounds,
               SqlValue val,
               const Column& column,
               std::unique_ptr<SerialComparator> comparator)
      : SortedFilter(data_bounds.data_start,
                     data_bounds.size,
                     val,
                     column.col_type(),
                     std::move(comparator)) {}

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(
      SqlValue val,
      const Column& column,
      std::unique_ptr<SerialComparator> comparator);

  void operator()(RowMap&) override;

 private:
  const void* data_start_;
  const uint32_t size_;
  const base::Optional<NumericType> val_;
  std::unique_ptr<SerialComparator> comparator_;
};

// Implementation of Filter for non nullable unsorted column. Implements linear
// algorithm of filtering.
class LinearFilter : public Filter {
 public:
  LinearFilter(const void* start,
               uint32_t size,
               SqlValue val,
               ColumnType type,
               std::unique_ptr<SerialComparator> comparator);

  LinearFilter(StorageDataBounds data_bounds,
               SqlValue val,
               const Column& column,
               std::unique_ptr<SerialComparator> comparator)
      : LinearFilter(data_bounds.data_start,
                     data_bounds.size,
                     val,
                     column.col_type(),
                     std::move(comparator)) {}

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(
      SqlValue val,
      const Column& column,
      std::unique_ptr<SerialComparator> comparator);

  void operator()(RowMap&) override;

 protected:
  void IncrementNextElementBy(uint32_t);
  BitVector Run();

  const void* next_el_;
  const uint32_t size_;
  const base::Optional<NumericType> val_;
  std::unique_ptr<SerialComparator> comparator_;
};

// Implementation of Filter for nullable unsorted column. Implements linear
// algorithm of filtering.
class NullableLinearFilter : public LinearFilter {
 public:
  NullableLinearFilter(bool is_dense,
                       const BitVector& bit_vector,
                       const void* start,
                       uint32_t size,
                       SqlValue val,
                       ColumnType type,
                       std::unique_ptr<SerialComparator> comparator);
  NullableLinearFilter(NullableDataBounds data_bounds,
                       SqlValue val,
                       const Column& column,
                       std::unique_ptr<SerialComparator> comparator)
      : NullableLinearFilter(column.IsDense(),
                             data_bounds.bit_vector,
                             data_bounds.data_start,
                             data_bounds.bit_vector.CountSetBits(),
                             val,
                             column.col_type(),
                             std::move(comparator)) {}

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(
      SqlValue val,
      const Column& column,
      std::unique_ptr<SerialComparator> comparator);

  void operator()(RowMap&) override;

 private:
  BitVector sparse_filter();
  BitVector dense_filter();

  bool is_dense_;
  const BitVector& data_bitvector_;
};

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_FILTERS_H_
