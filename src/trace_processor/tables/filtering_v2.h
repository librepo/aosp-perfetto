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
#include "src/trace_processor/tables/filtering_utils.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

template <typename T>
using stored_type = typename tc_internal::TypeHandler<T>::stored_type;

struct DataBounds {
  const void* data_start;
  uint32_t size;

  static base::StatusOr<DataBounds> Get(const Column& column, SqlValue val) {
    base::Optional<NumericType> var_val = GetNumericTypeVariant(column, val);
    if (!var_val)
      return base::Status("Value exceeds maximum size of the column type.");

    return std::visit(
        [&column](auto val_type) {
          using T = decltype(val_type);
          const auto& storage = column.storage<stored_type<T>>();
          const T* start = storage.vector().data();
          return DataBounds({start, static_cast<uint32_t>(storage.size())});
        },
        *var_val);
  }
};

struct NullableDataBounds {
  const void* data_start;
  const BitVector& bit_vector;

  static base::StatusOr<NullableDataBounds> Get(const Column& column,
                                                SqlValue val) {
    base::Optional<NumericType> var_val = GetNumericTypeVariant(column, val);
    if (!var_val)
      return base::Status("Value exceeds maximum size of the column type.");

    return std::visit(
        [&column](auto val_type) {
          using T = decltype(val_type);
          const auto& storage = column.storage<base::Optional<T>>();
          const std::vector<T>& data_vector = storage.non_null_vector();
          PERFETTO_DCHECK(data_vector.size() ==
                          storage.non_null_bit_vector().CountSetBits());
          return NullableDataBounds(
              {data_vector.data(), storage.non_null_bit_vector()});
        },
        *var_val);
  }
};

class Filter {
 public:
  virtual ~Filter();
  virtual BitVector operator()() = 0;
};

class LinearFilter : public Filter {
 public:
  LinearFilter(const void* start,
               uint32_t size,
               SqlValue val,
               ColumnType type,
               std::unique_ptr<SerialComparator> comparator);

  LinearFilter(DataBounds data_bounds,
               SqlValue val,
               const Column& column,
               std::unique_ptr<SerialComparator> comparator)
      : LinearFilter(data_bounds.data_start,
                     data_bounds.size,
                     val,
                     column.col_type(),
                     std::move(comparator)) {}

  BitVector operator()() override;

 protected:
  void IncrementNextElementBy(uint32_t);
  BitVector Run();

  const void* next_el_;
  const uint32_t size_;
  const base::Optional<NumericType> val_;
  std::unique_ptr<SerialComparator> comparator_;
};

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

  BitVector operator()() override;

 private:
  BitVector sparse_filter();
  BitVector dense_filter();

  bool is_dense_;
  const BitVector& data_bitvector_;
};

// class IndexFilter : public FilterAlgorithm {
//   // Same LinearFilter expect using uint32_t offsets.
// };

inline std::unique_ptr<SerialComparator> FetchComparator(const Column& column,
                                                         SqlValue val,
                                                         FilterOp op) {
  if (!IsColumnTypeNumeric(column.col_type()))
    PERFETTO_FATAL("Only numeric comparator is implemented");

  std::unique_ptr<SerialComparator> comparator;
  comparator.reset(new NumericComparator(column, val, op));
  return comparator;
}

inline base::StatusOr<std::unique_ptr<Filter>> FetchFilter(
    const Column& column,
    SqlValue val,
    std::unique_ptr<SerialComparator> comparator) {
  std::unique_ptr<Filter> filter;
  if (!column.IsNullable()) {
    base::StatusOr<DataBounds> data_bounds = DataBounds::Get(column, val);
    if (!data_bounds.ok())
      return data_bounds.status();

    filter.reset(new LinearFilter(data_bounds.value(), val, column,
                                  std::move(comparator)));

    return filter;
  }
  base::StatusOr<NullableDataBounds> data_bounds =
      NullableDataBounds::Get(column, val);
  if (!data_bounds.ok())
    return data_bounds.status();
  filter.reset(new NullableLinearFilter(data_bounds.value(), val, column,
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

  base::StatusOr<std::unique_ptr<Filter>> filter =
      FetchFilter(column, val, std::move(comparator));
  if (!filter.ok())
    return filter.status();

  BitVector bv = (*filter.value())();
  rm = RowMap(std::move(bv));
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
