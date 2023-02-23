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

#include "src/trace_processor/db/column.h"
#include "src/trace_processor/tables/filtering_utils.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

// Implementations of this class are used for comparison of series of data with
// one value and one operation, for example "greater than uint32_t 3". Each
// implementation should cover different type of data, for example numeric,
// strings or nullable.
class SerialComparator {
 public:
  virtual ~SerialComparator();
  virtual void FastSeriesComparison(const void* data_start,
                                    uint32_t num_elements,
                                    BitVector::Builder&) = 0;
  virtual void SlowSeriesComparison(const void* data_start,
                                    uint32_t num_elements,
                                    BitVector::Builder&) = 0;
  virtual void SortedSeriesComparison(const void* data_start,
                                      uint32_t num_elements,
                                      BitVector::Builder&) = 0;

 protected:
  static constexpr uint32_t kWordLenght = 64;
};

// Implements functions responsible for efficient serial comparison of numeric
// values to one provided value.
class NumericComparator : public SerialComparator {
 public:
  NumericComparator(const Column& column, SqlValue val, FilterOp op)
      : val_(GetNumericTypeVariant(column.col_type(), val)), op_(op) {}

  // Performance efficient comparison. Saves comparison results as BitVector
  // words.
  void FastSeriesComparison(const void* data_start,
                            uint32_t num_elements,
                            BitVector::Builder&) override;

  // Performance inefficient comparison. Should be used only for comparing
  // series (or part of series) which can't be saved as BitVector words. Usually
  // used for front and back of series.
  void SlowSeriesComparison(const void* data_start,
                            uint32_t num_elements,
                            BitVector::Builder&) override;

  void SortedSeriesComparison(const void*,
                              uint32_t,
                              BitVector::Builder&) override {
    return;
  }

 private:
  template <typename T>
  inline void TypedInternalFastPath(const T* start,
                                    uint32_t num_elements,
                                    BitVector::Builder& builder) {
    std::visit(
        [this, start, num_elements, &builder](auto comparator) {
          T typed_val = std::get<T>(*val_);
          for (uint32_t i = 0; i < num_elements; i += kWordLenght) {
            uint64_t word = 0;
            // SIMD
            for (uint32_t k = 0; k < kWordLenght; ++k) {
              bool compared = comparator(start[i + k], typed_val);
              word |= static_cast<uint64_t>(compared) << k;
            }
            builder.AppendWord(word);
          }
        },
        GetFilterOpVariant<T>(op_));
  }

  template <typename T>
  inline void TypedInternalSlowPath(const T* start,
                                    uint32_t num_elements,
                                    BitVector::Builder& builder) {
    std::visit(
        [this, start, num_elements, &builder](auto comparator) {
          T typed_val = std::get<T>(*val_);
          for (uint32_t i = 0; i < num_elements; ++i) {
            builder.Append(comparator(start[i], typed_val));
          }
        },
        GetFilterOpVariant<T>(op_));
  }

  std::pair<uint32_t, uint32_t> FindValInSeries(const void* start,
                                                uint32_t num_elements);

  const base::Optional<NumericType> val_;
  FilterOp op_;
};

// class IdFilter : public TypedFilter {};

// class StringFilter : public TypedFilter {};

// class DoubleIntFilter : public TypedFilter {};

// class NullableFilter : public TypedFilter {
//   NullableFilter(std::unique_ptr<TypedFilter>);
// };

template <typename T>
using stored_type = typename tc_internal::TypeHandler<T>::stored_type;

struct DataBounds {
  const void* data_start;
  uint32_t size;

  static base::Optional<DataBounds> Get(const Column& col, SqlValue val) {
    base::Optional<NumericType> var_val = GetNumericTypeVariant(col, val);
    if (!var_val) {
      return base::nullopt;
    }

    return std::visit(
        [&col](auto val_type) {
          using T = decltype(val_type);
          const auto& storage = col.storage<stored_type<T>>();
          const T* start = storage.vector().data();
          return DataBounds({start, static_cast<uint32_t>(storage.size())});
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

 private:
  void IncrementNextElementBy(uint32_t);

  const void* next_el_;
  const uint32_t size_;
  const base::Optional<NumericType> val_;
  std::unique_ptr<SerialComparator> comparator_;
};

// class IndexFilter : public FilterAlgorithm {
//   // Same LinearFilter expect using uint32_t offsets.
// };

inline void FilterInto(const Column& column,
                       FilterOp op,
                       SqlValue val,
                       RowMap& rm) {
  base::Optional<DataBounds> data_bounds_opt = DataBounds::Get(column, val);
  if (!data_bounds_opt)
    return;
  DataBounds data_bounds = *data_bounds_opt;
  PERFETTO_CHECK(rm.size() == data_bounds.size);

  // Create the valid comparator
  std::unique_ptr<SerialComparator> comparator;
  if (IsColumnTypeNumeric(column.col_type())) {
    comparator.reset(new NumericComparator(column, val, op));
  } else {
    PERFETTO_FATAL("Only numeric comparator is implemented");
  }

  std::unique_ptr<Filter> filter;
  if (column.IsSorted()) {
    PERFETTO_FATAL("Implementation only for unsorted data");
  } else {
    filter.reset(
        new LinearFilter(data_bounds, val, column, std::move(comparator)));
  }

  BitVector bv = (*filter)();
  rm = RowMap(std::move(bv));
}

inline void Filter_v2(const Column& col,
                      FilterOp op,
                      SqlValue val,
                      RowMap& rm) {
  PERFETTO_CHECK(!col.IsSorted());
  PERFETTO_CHECK(!col.IsNullable());
  FilterInto(col, op, val, rm);
}

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_FILTERING_V2_H_
