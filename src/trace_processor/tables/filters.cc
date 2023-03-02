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

#include "src/trace_processor/tables/filters.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

Filter::~Filter() = default;

namespace {

// Implementation of Filter for IS NULL and IS NOT NULL queries on non nullable
// columns.
class NullNonNullableFilter : public Filter {
 public:
  NullNonNullableFilter(uint32_t size, FilterOp op) : size_(size), op_(op) {}
  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(const Column& column,
                                                           FilterOp op) {
    StorageDataBounds data_bounds = StorageDataBounds::Create(column).value();
    return std::unique_ptr<Filter>(
        new NullNonNullableFilter(data_bounds.size, op));
  }
  void operator()(RowMap& rm) override {
    // The only sensible equality is with IS NOT NULL. All others will not
    // match any results.
    if (op_ == FilterOp::kIsNotNull) {
      rm = RowMap(BitVector(size_, true));
      return;
    }
    rm = RowMap(BitVector(size_, false));
  }

 private:
  const uint32_t size_;
  const FilterOp op_;
};

// Implementation of Filter for IS NULL and IS NOT NULL queries on nullable
// columns.
class NullNullableFilter : public Filter {
 public:
  NullNullableFilter(uint32_t size, FilterOp op, const BitVector& bit_vector)
      : size_(size), op_(op), bv_data(bit_vector) {}

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(const Column& column,
                                                           FilterOp op) {
    NullableStorageDataBounds data_bounds =
        NullableStorageDataBounds::Create(column).value();
    return std::unique_ptr<Filter>(new NullNullableFilter(
        data_bounds.bit_vector.size(), op, data_bounds.bit_vector));
  }

  void operator()(RowMap& rm) override {
    // We can only use operations IsNull (flip bit vector) and IsNotNull
    // (ignore). All others will not match any results.

    // For not null values
    if (op_ == FilterOp::kIsNotNull) {
      rm = RowMap(bv_data.Copy());
      return;
    }

    if (op_ == FilterOp::kIsNull) {
      rm = RowMap(bv_data.Not());
      return;
    }

    rm = RowMap(BitVector(size_, false));
  }

 private:
  const uint32_t size_;
  const FilterOp op_;
  const BitVector& bv_data;
};

// Implementation of Filter for non nullable sorted columns.
class SortedFilter : public Filter {
 public:
  SortedFilter(const void* start,
               uint32_t size,
               SqlValue val,
               ColumnType type,
               std::unique_ptr<ContiguousComparator> comparator)
      : data_start_(start),
        size_(size),
        val_(GetNumericTypeVariant(type, val)),
        comparator_(std::move(comparator)) {}

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(
      SqlValue val,
      const Column& column,
      std::unique_ptr<ContiguousComparator> comparator) {
    base::StatusOr<StorageDataBounds> data_bounds =
        StorageDataBounds::Create(column, val);
    if (!data_bounds.ok()) {
      return data_bounds.status();
    }
    return std::unique_ptr<Filter>(
        new SortedFilter(data_bounds->data_start, data_bounds->size, val,
                         column.col_type(), std::move(comparator)));
  }

  void operator()(RowMap& rm) override {
    if (!val_) {
      rm.Clear();
      return;
    }
    comparator_->SortedSeriesComparison(data_start_, size_, rm);
  }

 private:
  const void* data_start_;
  const uint32_t size_;
  const base::Optional<NumericValue> val_;
  std::unique_ptr<ContiguousComparator> comparator_;
};

// Implementation of Filter for non nullable unsorted column. Implements linear
// algorithm of filtering.
class LinearFilter : public Filter {
 public:
  LinearFilter(const void* start,
               uint32_t size,
               SqlValue val,
               ColumnType type,
               std::unique_ptr<ContiguousComparator> comparator)
      : next_el_(start),
        size_(size),
        val_(GetNumericTypeVariant(type, val)),
        comparator_(std::move(comparator)) {}

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(
      SqlValue val,
      const Column& column,
      std::unique_ptr<ContiguousComparator> comparator) {
    base::StatusOr<StorageDataBounds> data_bounds =
        StorageDataBounds::Create(column, val);
    if (!data_bounds.ok())
      return data_bounds.status();

    return std::unique_ptr<Filter>(
        new LinearFilter(data_bounds->data_start, data_bounds->size, val,
                         column.col_type(), std::move(comparator)));
  }

  void operator()(RowMap& rm) override {
    BitVector bv = Run();
    rm = RowMap(std::move(bv));
  }

 protected:
  void IncrementNextElementBy(uint32_t n) {
    if (!val_)
      return;

    std::visit(
        [this, n](auto val) {
          using T = decltype(val);
          const T* typed_next_el = static_cast<const T*>(next_el_);
          typed_next_el += n;
          next_el_ = static_cast<const void*>(typed_next_el);
        },
        *val_);
  }

  BitVector Run() {
    if (!val_) {
      return BitVector(size_);
    }
    BitVector::Builder builder(size_);

    // Slow path: we compare <64 elements and append to get us to a word
    // boundary.
    uint32_t front_elements = builder.BitsUntilWordBoundaryOrFull();
    comparator_->SlowSeriesComparison(next_el_, front_elements, builder);
    IncrementNextElementBy(front_elements);

    // Fast path: we compare as many groups of 64 elements as we can.
    // This should be very easy for the compiler to auto-vectorize.
    uint32_t fast_path_elements = builder.BitsInCompleteWordsUntilFull();
    comparator_->FastSeriesComparison(next_el_, fast_path_elements, builder);
    IncrementNextElementBy(fast_path_elements);

    // Slow path: we compare <64 elements and append to fill the Builder.
    uint32_t back_elements = builder.BitsUntilFull();
    comparator_->SlowSeriesComparison(next_el_, back_elements, builder);

    return std::move(builder).Build();
  }

  const void* next_el_;
  const uint32_t size_;
  const base::Optional<NumericValue> val_;
  std::unique_ptr<ContiguousComparator> comparator_;
};

// Implementation of Filter for nullable unsorted column. Implements linear
// algorithm of filtering.
class NullableLinearFilter : public LinearFilter {
 public:
  NullableLinearFilter(const BitVector& bit_vector,
                       const void* start,
                       uint32_t size,
                       SqlValue val,
                       ColumnType type,
                       std::unique_ptr<ContiguousComparator> comparator)
      : LinearFilter(start, size, val, type, std::move(comparator)),
        data_bitvector_(bit_vector) {}

  static base::StatusOr<std::unique_ptr<Filter>> GetUnique(
      SqlValue val,
      const Column& column,
      std::unique_ptr<ContiguousComparator> comparator) {
    base::StatusOr<NullableStorageDataBounds> data_bounds =
        NullableStorageDataBounds::Create(column, val);
    if (!data_bounds.ok())
      return data_bounds.status();
    return std::unique_ptr<Filter>(new NullableLinearFilter(
        data_bounds->bit_vector, data_bounds->data_start,
        data_bounds->bit_vector.CountSetBits(), val, column.col_type(),
        std::move(comparator)));
  }

  void operator()(RowMap& rm) override {
    BitVector filtered_data = Run();

    BitVector prev_bit_vector = data_bitvector_.Copy();
    prev_bit_vector.UpdateSetBits(filtered_data);

    rm = RowMap(std::move(prev_bit_vector));
  }

 private:
  const BitVector& data_bitvector_;
};

}  // namespace

base::StatusOr<std::unique_ptr<Filter>> FetchFilter(
    const Column& column,
    SqlValue val,
    FilterOp op,
    std::unique_ptr<ContiguousComparator> comparator) {
  std::unique_ptr<Filter> filter;
  // For comparing with NULL we need to use separate comparators.
  if (val.is_null()) {
    if (column.IsNullable())
      return NullNullableFilter::GetUnique(column, op);

    return NullNonNullableFilter::GetUnique(column, op);
  }

  // Filters for sorted columns.
  if (column.IsSorted()) {
    if (column.IsNullable())
      PERFETTO_ELOG("Not implemented");
    return SortedFilter::GetUnique(val, column, std::move(comparator));
  }

  // Filters for nullable columns.
  if (column.IsNullable())
    return NullableLinearFilter::GetUnique(val, column, std::move(comparator));

  // Filter for nonnullable columns.
  return LinearFilter::GetUnique(val, column, std::move(comparator));
}

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

// IterateSetBits
