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

#ifndef SRC_TRACE_PROCESSOR_TABLES_COMPARATORS_H_
#define SRC_TRACE_PROCESSOR_TABLES_COMPARATORS_H_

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
// strings or ids.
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
                                      RowMap&) = 0;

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
  // used for front (bits until word boundary) and back (bits until full) of
  // series.
  void SlowSeriesComparison(const void* data_start,
                            uint32_t num_elements,
                            BitVector::Builder&) override;

  // Algorithm for sorted comparison. Based on binary search.
  void SortedSeriesComparison(const void* data_start,
                              uint32_t num_elements,
                              RowMap& rm) override;

 private:
  // Templated version of FastPathComparison.
  template <typename T>
  inline void TypedFastPathComparison(const T* start,
                                      uint32_t num_elements,
                                      BitVector::Builder& builder) {
    std::visit(
        [this, start, num_elements, &builder](auto comparator) {
          T typed_val = std::get<T>(*val_);
          for (uint32_t i = 0; i < num_elements; i += kWordLenght) {
            uint64_t word = 0;
            // This part should be optimised by SIMD and is expected to be fast.
            for (uint32_t k = 0; k < kWordLenght; ++k) {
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

  // std::distance to std::upper_bound from start. Implemented this way to
  // prevent templating.
  inline uint32_t DistanceToUpperBound(const void* start,
                                       uint32_t num_elements);

  // std::distance to std::lower_bound from start. Implemented this way to
  // prevent templating.
  inline uint32_t DistanceToLowerBound(const void* start,
                                       uint32_t num_elements);

  const base::Optional<NumericType> val_;
  FilterOp op_;
};

// class IdFilter : public TypedFilter {};

// class StringFilter : public TypedFilter {};

// class DoubleIntFilter : public TypedFilter {};

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_COMPARATORS_H_
