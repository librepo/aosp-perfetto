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

#ifndef SRC_TRACE_PROCESSOR_DB_NUMERIC_COMPARATORS_H_
#define SRC_TRACE_PROCESSOR_DB_NUMERIC_COMPARATORS_H_

#include <variant>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/db/comparators.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

// All viable numeric values for ColumnTypes.
using NumericValue = std::variant<uint32_t, int32_t, int64_t, double_t>;

// Based on SqlValue and ColumnType, casts SqlValue to proper type, returns
// std::nullopt if SqlValue can't be cast and should be considered invalid for
// comparison.
inline std::optional<NumericValue> GetNumericTypeVariant(ColumnType type,
                                                         SqlValue val) {
  if (val.is_null())
    return std::nullopt;

  switch (type) {
    case ColumnType::kDouble:
      return val.AsDouble();
    case ColumnType::kInt64:
      return val.AsLong();
    case ColumnType::kInt32:
      if (val.AsLong() > std::numeric_limits<int32_t>::max() ||
          val.AsLong() < 0)
        return std::nullopt;
      return static_cast<int32_t>(val.AsLong());
    case ColumnType::kUint32:
      if (val.AsLong() > std::numeric_limits<uint32_t>::max() ||
          val.AsLong() < std::numeric_limits<uint32_t>::min())
        return std::nullopt;
      return static_cast<uint32_t>(val.AsLong());
    case ColumnType::kString:
    case ColumnType::kDummy:
    case ColumnType::kId:
      PERFETTO_DLOG("Column type variants support only numeric types");
      return std::nullopt;
  }
}

// Based on SqlValue and ColumnType, casts SqlValue to proper type, returns
// std::nullopt if SqlValue can't be cast and should be considered invalid for
// comparison.
inline std::optional<NumericValue> GetNumericTypeVariant(const Column& col,
                                                         SqlValue val) {
  return GetNumericTypeVariant(col.col_type(), val);
}

template <typename T>
struct Clear {
  bool operator()(T, T) { return false; }
};

// Using the fact that binary operators in std are operators() of classes, we
// can wrap those classes in variants and use them for std::visit in
// SerialComparators. This helps prevent excess templating and switches.
template <typename T>
using FilterOpVariant = std::variant<std::greater<T>,
                                     std::greater_equal<T>,
                                     std::less<T>,
                                     std::less_equal<T>,
                                     std::equal_to<T>,
                                     std::not_equal_to<T>,
                                     Clear<T>>;

// Fetch std binary comparator class based on FilterOp. Can be used in
// std::visit for comparison.
template <typename T>
FilterOpVariant<T> GetFilterOpVariant(FilterOp op) {
  switch (op) {
    case FilterOp::kEq:
      return FilterOpVariant<T>(std::equal_to<T>());
    case FilterOp::kNe:
      return FilterOpVariant<T>(std::not_equal_to<T>());
    case FilterOp::kGe:
      return FilterOpVariant<T>(std::greater_equal<T>());
    case FilterOp::kGt:
      return FilterOpVariant<T>(std::greater<T>());
    case FilterOp::kLe:
      return FilterOpVariant<T>(std::less_equal<T>());
    case FilterOp::kLt:
      return FilterOpVariant<T>(std::less<T>());
    case FilterOp::kGlob:
    case FilterOp::kIsNotNull:
    case FilterOp::kIsNull:
      PERFETTO_DLOG("Can only filter numeric");
      return FilterOpVariant<T>(Clear<T>());
  }
  PERFETTO_DFATAL("GCC requirement for non void functions");
}

// Non typed numeric bounds of storage data.
struct StorageDataBounds {
  template <typename T>
  using stored_type = typename tc_internal::TypeHandler<T>::stored_type;

  const void* data_start;
  uint32_t size;

  static base::StatusOr<StorageDataBounds> Create(const Column& column,
                                                  SqlValue val) {
    std::optional<NumericValue> var_val = GetNumericTypeVariant(column, val);
    if (!var_val)
      return Create(column);

    return std::visit(
        [&column](auto val_type) {
          using T = decltype(val_type);
          const auto& storage = column.storage<stored_type<T>>();
          const T* start = storage.vector().data();
          return StorageDataBounds(
              {start, static_cast<uint32_t>(storage.size())});
        },
        *var_val);
  }

  static base::StatusOr<StorageDataBounds> Create(const Column& column) {
    // We know that value exists at it's not exceeding any bounds.
    NumericValue var_val = *GetNumericTypeVariant(column, SqlValue::Long(0));

    return std::visit(
        [&column](auto val_type) {
          using T = decltype(val_type);
          const auto& storage = column.storage<stored_type<T>>();
          return StorageDataBounds(
              {nullptr, static_cast<uint32_t>(storage.size())});
        },
        var_val);
  }
};

// Non typed numeric bounds of nullable storage data.
struct NullableStorageDataBounds {
  const void* data_start;
  const BitVector& bit_vector;

  static base::StatusOr<NullableStorageDataBounds> Create(const Column& column,
                                                          SqlValue val) {
    std::optional<NumericValue> var_val = GetNumericTypeVariant(column, val);
    if (!var_val)
      return Create(column);

    return std::visit(
        [&column](auto val_type) {
          using T = decltype(val_type);
          const auto& storage = column.storage<std::optional<T>>();
          const std::vector<T>& data_vector = storage.non_null_vector();
          PERFETTO_DCHECK(data_vector.size() ==
                          storage.non_null_bit_vector().CountSetBits());
          return NullableStorageDataBounds(
              {data_vector.data(), storage.non_null_bit_vector()});
        },
        *var_val);
  }

  static base::StatusOr<NullableStorageDataBounds> Create(
      const Column& column) {
    std::optional<NumericValue> var_val =
        GetNumericTypeVariant(column, SqlValue::Long(0));
    if (!var_val)
      return base::Status("Value exceeds maximum size of the column type.");

    return std::visit(
        [&column](auto val_type) {
          using T = decltype(val_type);
          const auto& storage = column.storage<std::optional<T>>();
          return NullableStorageDataBounds(
              {nullptr, storage.non_null_bit_vector()});
        },
        *var_val);
  }
};

// Implements functions responsible for efficient serial comparison of numeric
// values to one provided value.
class NumericComparator : public ContiguousComparator {
 public:
  NumericComparator(const Column& column, SqlValue val, FilterOp op)
      : val_(GetNumericTypeVariant(column.col_type(), val)), op_(op) {}

  // Performance efficient comparison. Saves comparison results as BitVector
  // words.
  void FastSeriesComparison(const void* data_start,
                            uint32_t num_elements,
                            BitVector::Builder&) const override;

  // Performance inefficient comparison. Should be used only for comparing
  // series (or part of series) which can't be saved as BitVector words. Usually
  // used for front (bits until word boundary) and back (bits until full) of
  // series.
  void SlowSeriesComparison(const void* data_start,
                            uint32_t num_elements,
                            BitVector::Builder&) const override;

  // Algorithm for sorted comparison. Based on binary search.
  void SortedSeriesComparison(const void* data_start,
                              uint32_t num_elements,
                              RowMap& rm) const override;

 private:
  // Templated version of FastPathComparison.
  template <typename T>
  inline void TypedFastPathComparison(const T* start,
                                      uint32_t num_elements,
                                      BitVector::Builder& builder) const {
    if (!val_) {
      builder.Skip(num_elements);
      return;
    }
    std::visit(
        [this, start, num_elements, &builder](auto comparator) {
          T typed_val = std::get<T>(*val_);
          for (uint32_t i = 0; i < num_elements; i += BitVector::BitsInWord()) {
            uint64_t word = 0;
            // This part should be optimised by SIMD and is expected to be fast.
            for (uint32_t k = 0; k < BitVector::BitsInWord(); ++k) {
              bool comp_result = comparator(start[i + k], typed_val);
              word |= static_cast<uint64_t>(comp_result) << k;
            }
            builder.AppendWord(word);
          }
        },
        GetFilterOpVariant<T>(op_));
  }

  // Templated version of SlowPathComparison.
  template <typename T>
  inline void TypedSlowPathComparison(const T* start,
                                      uint32_t num_elements,
                                      BitVector::Builder& builder) const {
    if (!val_) {
      builder.Skip(num_elements);
      return;
    }
    std::visit(
        [this, start, num_elements, &builder](auto comparator) {
          T typed_val = std::get<T>(*val_);
          for (uint32_t i = 0; i < num_elements; ++i) {
            builder.Append(comparator(start[i], typed_val));
          }
        },
        GetFilterOpVariant<T>(op_));
  }

  // std::distance to std::upper_bound from start. Implemented this way to
  // prevent templating.
  inline uint32_t UpperBoundIndex(const void* start,
                                  uint32_t num_elements) const;

  // std::distance to std::lower_bound from start. Implemented this way to
  // prevent templating.
  inline uint32_t LowerBoundIndex(const void* start,
                                  uint32_t num_elements) const;

  const std::optional<NumericValue> val_;
  FilterOp op_;
};

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_NUMERIC_COMPARATORS_H_
