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
                                    uint32_t no_elements,
                                    BitVector::Builder&) = 0;
  virtual void SlowSeriesComparison(const void* data_start,
                                    uint32_t no_elements,
                                    BitVector::Builder&) = 0;
  virtual void SortedSeriesComparison(const void* data_start,
                                      uint32_t no_elements,
                                      BitVector::Builder&) = 0;

 protected:
  static constexpr uint32_t kWordLenght = 64;
};

// Implements functions responsible for efficient serial comparison of numeric
// values to one provided value.
class NumericComparator : public SerialComparator {
 public:
  NumericComparator(const Column& column, SqlValue val, FilterOp op)
      : col_var_(GetColumnTypeVariant(column.col_type(), val)),
        val_(comparator_value(col_var_)),
        op_(op) {}

  // Performance efficient comparison. Saves comparison results as BitVector
  // words.
  void FastSeriesComparison(const void* data_start,
                            uint32_t no_elements,
                            BitVector::Builder&);

  // Performance inefficient comparison. Should be used only for comparing
  // series (or part of series) which can't be saved as BitVector words. Usually
  // used for front and back of series.
  void SlowSeriesComparison(const void* data_start,
                            uint32_t no_elements,
                            BitVector::Builder&);

  // Performance efficient comparison on sorted data. Should be used where
  // possible.
  void SortedSeriesComparison(const void* data_start,
                              uint32_t no_elements,
                              BitVector::Builder&);

 private:
  template <typename T>
  void TypedInternalFastPath(const void* start,
                             uint32_t no_elements,
                             BitVector::Builder& builder) {
    std::visit(
        [this, start, no_elements, &builder](auto comp) {
          T typed_val = *static_cast<const T*>(val_);
          const T* typed_start = static_cast<const T*>(start);
          for (uint32_t i = 0; i < no_elements; i += kWordLenght) {
            uint64_t word = 0;
            for (uint32_t k = 0; k < kWordLenght; ++k) {
              bool compared = comp(typed_val, typed_start[i + k]);
              word |= static_cast<uint64_t>(compared) << k;
            }
            builder.AppendWord(word);
          }
        },
        GetFilterOpVariant<T>(op_));
  }

  template <typename T>
  void TypedInternalSlowPath(const void* start,
                             uint32_t no_elements,
                             BitVector::Builder& builder) {
    std::visit(
        [this, start, no_elements, &builder](auto comp) {
          T typed_val = *static_cast<const T*>(val_);
          const T* typed_start = static_cast<const T*>(start);
          for (uint32_t i = 0; i < no_elements; ++i) {
            builder.Append(comp(typed_val, typed_start[i]));
          }
        },
        GetFilterOpVariant<T>(op_));
  }

  std::pair<uint32_t, uint32_t> FindValInSeries(const void* start,
                                                uint32_t no_elements);

  const ColumnTypeVariant col_var_;
  const void* val_;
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
  const void* start;
  const void* end;
  uint32_t size;

  static DataBounds Get(const Column& col, SqlValue val) {
    return std::visit(
        [&col](auto col_type) {
          const ColumnStorage<stored_type<decltype(col_type)>>& storage =
              col.storage<stored_type<decltype(col_type)>>();
          const decltype(col_type)* typed_start = storage.vector().data();
          const decltype(col_type)* typed_end = typed_start + storage.size();
          return DataBounds({typed_start, typed_end,
                             static_cast<uint32_t>(typed_end - typed_start)});
        },
        GetColumnTypeVariant(col, val));
  }
};

class FilterAlgorithm {
 public:
  virtual ~FilterAlgorithm() = 0;
  virtual BitVector operator()() = 0;
};

class LinearFilter : public FilterAlgorithm {
 public:
  LinearFilter(const void* start,
               const void* end,
               SqlValue val,
               ColumnType type,
               std::unique_ptr<SerialComparator> comparator);

  LinearFilter(DataBounds data_bounds,
               SqlValue val,
               const Column& column,
               std::unique_ptr<SerialComparator> comparator)
      : LinearFilter(data_bounds.start,
                     data_bounds.end,
                     val,
                     column.col_type(),
                     std::move(comparator)) {}

  BitVector operator()();

 private:
  void IncrementNextElementBy(uint32_t);

  const void* next_el_;
  const void* end_;
  const ColumnTypeVariant col_variant_;
  std::unique_ptr<SerialComparator> comparator_;
};

// class IndexFilter : public FilterAlgorithm {
//   // Same LinearFilter expect using uint32_t offsets.
// };

inline void Filter(const Column& col, FilterOp op, SqlValue val, RowMap& rm) {
  DataBounds data_bounds = DataBounds::Get(col, val);
  PERFETTO_CHECK(rm.size() == data_bounds.size);
  std::unique_ptr<NumericComparator> comparator(
      new NumericComparator(col, val, op));
  LinearFilter linear_filter(data_bounds, val, col, std::move(comparator));
  BitVector bv = linear_filter();
  rm = RowMap(std::move(bv));
}

inline void Filter_v2(const Column& col,
                      FilterOp op,
                      SqlValue val,
                      RowMap& rm) {
  PERFETTO_CHECK(!col.IsSorted());
  PERFETTO_CHECK(!col.IsNullable());
  Filter(col, op, val, rm);
}

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_FILTERING_V2_H_
