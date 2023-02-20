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

#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

class ColumnTypeVariant {
 public:
  ColumnTypeVariant(ColumnType const type, SqlValue const val)
      : var_(get_variant(type, val)) {}

  using Variant = std::variant<uint32_t, uint64_t, int32_t, int64_t, double_t>;

  Variant variant() const { return var_; }

  uint32_t sizeof_type() {
    return std::visit(
        [](auto var) -> uint32_t { return sizeof(decltype(var)); }, var_);
  }

  const void* value() const {
    return std::visit(
        [](const auto& var) { return static_cast<const void*>(&var); }, var_);
  }

 private:
  Variant get_variant(ColumnType type, SqlValue val);
  Variant const var_;
};

template <typename T>
using FilterOpVariant = std::variant<std::greater<T>,
                                     std::greater_equal<T>,
                                     std::less<T>,
                                     std::less_equal<T>,
                                     std::equal_to<T>,
                                     std::not_equal_to<T>>;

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
      PERFETTO_FATAL("Can only filter numeric");
  }
}

class Comparator {
 public:
  virtual ~Comparator();
  virtual void FastPath(const void*, uint32_t, BitVector::Builder&) = 0;
  virtual void SlowPath(const void*, uint32_t, BitVector::Builder&) = 0;
  virtual void SortedPath() = 0;
};

using ComparisonFunction =
    std::function<void(const void*, uint32_t, BitVector::Builder&)>;

class NumericComparator : public Comparator {
 public:
  NumericComparator(const ColumnTypeVariant col_var, const FilterOp op)
      : col_var_(col_var), val_(col_var.value()), op_(op) {}
  void FastPath(const void*, uint32_t, BitVector::Builder&);
  void SlowPath(const void*, uint32_t, BitVector::Builder&);
  void SortedPath();

 private:
  template <typename T>
  void TypedInternalFastPath(const void* start,
                             uint32_t no_elements,
                             BitVector::Builder& builder) {
    std::visit(
        [this, start, no_elements, &builder](auto comp) {
          T typed_val = *static_cast<const T*>(val_);
          const T* typed_start = static_cast<const T*>(start);
          for (uint32_t i = 0; i < no_elements; i += 64) {
            uint64_t word = 0;
            for (uint32_t k = 0; k < 64; ++k) {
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

class FilterAlgorithm {
 public:
  virtual ~FilterAlgorithm() = 0;
  virtual BitVector Filter() = 0;
};

template <typename T>
using stored_type = typename tc_internal::TypeHandler<T>::stored_type;

class LinearFilter : public FilterAlgorithm {
 public:
  LinearFilter(const void* start,
               const void* end,
               SqlValue val,
               ColumnType type,
               std::unique_ptr<Comparator> filter);

  BitVector Filter();

 private:
  void IncrementNextElementBy(uint32_t);

  const void* next_el_;
  const void* end_;
  const ColumnTypeVariant col_variant_;
  const void* val_;
  std::unique_ptr<Comparator> filter_;
};

// class IndexFilter : public FilterAlgorithm {
//   // Same LinearFilter expect using uint32_t offsets.
// };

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
        ColumnTypeVariant(col.col_type(), val).variant());
  }
};

static void Filter(const Column& col, FilterOp op, SqlValue val, RowMap& rm) {
  DataBounds data_bounds = DataBounds::Get(col, val);
  PERFETTO_CHECK(rm.size() == data_bounds.size);
  std::unique_ptr<NumericComparator> comparator(
      new NumericComparator(ColumnTypeVariant(col.col_type(), val), op));
  LinearFilter filter(data_bounds.start, data_bounds.end, val, col.col_type(),
                      std::move(comparator));
  BitVector bv = filter.Filter();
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
