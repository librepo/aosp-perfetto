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

#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

Filter::~Filter() = default;

NullNonNullableFilter::NullNonNullableFilter(uint32_t size, FilterOp op)
    : size_(size), op_(op) {}

base::StatusOr<std::unique_ptr<Filter>> NullNonNullableFilter::GetUnique(
    const Column& column,
    FilterOp op) {
  StorageDataBounds data_bounds = StorageDataBounds::Get(column).value();
  return std::unique_ptr<Filter>(
      new NullNonNullableFilter(data_bounds.size, op));
}

void NullNonNullableFilter::operator()(RowMap& rm) {
  // The only sensible equality is with IsNotNull. All others will not
  // match any results.
  if (op_ == FilterOp::kIsNotNull) {
    rm = RowMap(BitVector(size_, true));
    return;
  }
  rm = RowMap(BitVector(size_, false));
}

NullNullableFilter::NullNullableFilter(uint32_t size,
                                       FilterOp op,
                                       const BitVector& bit_vector)
    : size_(size), op_(op), bv_data(bit_vector) {}

base::StatusOr<std::unique_ptr<Filter>> NullNullableFilter::GetUnique(
    const Column& column,
    FilterOp op) {
  NullableDataBounds data_bounds = NullableDataBounds::Get(column).value();
  return std::unique_ptr<Filter>(new NullNullableFilter(
      data_bounds.bit_vector.size(), op, data_bounds.bit_vector));
}

void NullNullableFilter::operator()(RowMap& rm) {
  // We can only use operations IsNull (flip bit vector) and IsNotNull (ignore).
  // All others will not match any results.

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

SortedFilter::SortedFilter(const void* start,
                           uint32_t size,
                           SqlValue val,
                           ColumnType type,
                           std::unique_ptr<SerialComparator> comparator)
    : data_start_(start),
      size_(size),
      val_(GetNumericTypeVariant(type, val)),
      comparator_(std::move(comparator)){};

base::StatusOr<std::unique_ptr<Filter>> SortedFilter::GetUnique(
    SqlValue val,
    const Column& column,
    std::unique_ptr<SerialComparator> comparator) {
  base::StatusOr<StorageDataBounds> data_bounds =
      StorageDataBounds::Get(column, val);
  if (!data_bounds.ok()) {
    return data_bounds.status();
  }
  return std::unique_ptr<Filter>(
      new SortedFilter(data_bounds->data_start, data_bounds->size, val,
                       column.col_type(), std::move(comparator)));
}

void SortedFilter::operator()(RowMap& rm) {
  if (!val_) {
    rm.Clear();
    return;
  }
  comparator_->SortedSeriesComparison(data_start_, size_, rm);
}

LinearFilter::LinearFilter(const void* start,
                           uint32_t size,
                           SqlValue val,
                           ColumnType type,
                           std::unique_ptr<SerialComparator> comparator)
    : next_el_(start),
      size_(size),
      val_(GetNumericTypeVariant(type, val)),
      comparator_(std::move(comparator)){};

base::StatusOr<std::unique_ptr<Filter>> LinearFilter::GetUnique(
    SqlValue val,
    const Column& column,
    std::unique_ptr<SerialComparator> comparator) {
  base::StatusOr<StorageDataBounds> data_bounds =
      StorageDataBounds::Get(column, val);
  if (!data_bounds.ok())
    return data_bounds.status();

  return std::unique_ptr<Filter>(
      new LinearFilter(data_bounds->data_start, data_bounds->size, val,
                       column.col_type(), std::move(comparator)));
}

void LinearFilter::IncrementNextElementBy(uint32_t n) {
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

BitVector LinearFilter::Run() {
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

void LinearFilter::operator()(RowMap& rm) {
  BitVector bv = Run();
  rm = RowMap(std::move(bv));
}

NullableLinearFilter::NullableLinearFilter(
    bool is_dense,
    const BitVector& bit_vector,
    const void* start,
    uint32_t size,
    SqlValue val,
    ColumnType type,
    std::unique_ptr<SerialComparator> comparator)
    : LinearFilter(start, size, val, type, std::move(comparator)),
      is_dense_(is_dense),
      data_bitvector_(bit_vector) {}

base::StatusOr<std::unique_ptr<Filter>> NullableLinearFilter::GetUnique(
    SqlValue val,
    const Column& column,
    std::unique_ptr<SerialComparator> comparator) {
  base::StatusOr<NullableDataBounds> data_bounds =
      NullableDataBounds::Get(column, val);
  if (!data_bounds.ok())
    return data_bounds.status();
  return std::unique_ptr<Filter>(new NullableLinearFilter(
      column.IsDense(), data_bounds->bit_vector, data_bounds->data_start,
      data_bounds->bit_vector.CountSetBits(), val, column.col_type(),
      std::move(comparator)));
}

void NullableLinearFilter::operator()(RowMap& rm) {
  if (is_dense_)
    rm = RowMap(dense_filter());
  rm = RowMap(sparse_filter());
}

BitVector NullableLinearFilter::dense_filter() {
  PERFETTO_FATAL("Dense filter is not implemented");
}

BitVector NullableLinearFilter::sparse_filter() {
  BitVector prev_bit_vector = data_bitvector_.Copy();
  BitVector filtered_data = Run();
  prev_bit_vector.UpdateSetBits(filtered_data);

  return prev_bit_vector;
}

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

// IterateSetBits
