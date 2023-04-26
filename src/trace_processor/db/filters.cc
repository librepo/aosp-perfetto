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

#include "src/trace_processor/db/filters.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

ColumnPropertySieve::~ColumnPropertySieve() = default;

namespace {

// Implementation of Filter for non nullable unsorted column.
class ColumnSieve : public ColumnPropertySieve {
 public:
  static base::StatusOr<std::unique_ptr<ColumnPropertySieve>>
  Create(FilterOp op, SqlValue val, const Column& column) {
    // TODO(mayzner): make it agnostic to type.
    base::StatusOr<StorageDataBounds> data_bounds =
        StorageDataBounds::Create(column, val);
    if (!data_bounds.ok())
      return data_bounds.status();

    return std::unique_ptr<ColumnPropertySieve>(
        new ColumnSieve(op, data_bounds->data_start, data_bounds->size, val,
                        column.col_type()));
  }

  void operator()(RowMap& rm, const ContiguousComparator& comp) override {
    if (op_ == FilterOp::kIsNull) {
      comp.IsNullSeriesComparison(rm);
      return;
    }
    if (op_ == FilterOp::kIsNotNull) {
      comp.IsNotNullSeriesComparison(rm);
      return;
    }
    BitVector bv = Run(std::move(comp));
    rm.Intersect(RowMap(std::move(bv)));
  }

 protected:
  ColumnSieve(const FilterOp op,
              const void* start,
              uint32_t size,
              SqlValue val,
              ColumnType type)
      : op_(op),
        next_el_(start),
        size_(size),
        val_(GetNumericTypeVariant(type, val)) {}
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

  // Compares all elements and returns a BitVector with matched data.
  BitVector Run(const ContiguousComparator& comp) {
    if (!val_) {
      return BitVector(size_);
    }
    BitVector::Builder builder(size_);

    // Slow path: we compare <64 elements and append to get us to a word
    // boundary.
    uint32_t front_elements = builder.BitsUntilWordBoundaryOrFull();
    comp.SlowSeriesComparison(next_el_, front_elements, builder);
    IncrementNextElementBy(front_elements);

    // Fast path: we compare as many groups of 64 elements as we can.
    // This should be very easy for the compiler to auto-vectorize.
    uint32_t fast_path_elements = builder.BitsInCompleteWordsUntilFull();
    comp.FastSeriesComparison(next_el_, fast_path_elements, builder);
    IncrementNextElementBy(fast_path_elements);

    // Slow path: we compare <64 elements and append to fill the Builder.
    uint32_t back_elements = builder.BitsUntilFull();
    comp.SlowSeriesComparison(next_el_, back_elements, builder);

    return std::move(builder).Build();
  }
  const FilterOp op_;
  const void* next_el_;
  const uint32_t size_;
  // TODO(mayzner): make it agnostic to type.
  const std::optional<NumericValue> val_;
};

// Implementation of Filter for non nullable sorted columns.
class SortedColumnSieve : public ColumnPropertySieve {
 public:
  static base::StatusOr<std::unique_ptr<ColumnPropertySieve>>
  Create(FilterOp op, SqlValue val, const Column& column) {
    base::StatusOr<StorageDataBounds> data_bounds =
        StorageDataBounds::Create(column, val);
    if (!data_bounds.ok()) {
      return data_bounds.status();
    }
    return std::unique_ptr<ColumnPropertySieve>(
        new SortedColumnSieve(op, data_bounds->data_start, data_bounds->size,
                              val, column.col_type()));
  }

  void operator()(RowMap& rm, const ContiguousComparator& comp) override {
    if (!val_) {
      rm.Clear();
      return;
    }
    if (op_ == FilterOp::kIsNull) {
      comp.IsNullSeriesComparison(rm);
      return;
    }
    if (op_ == FilterOp::kIsNotNull) {
      comp.IsNotNullSeriesComparison(rm);
      return;
    }
    comp.SortedSeriesComparison(data_start_, size_, rm);
  }

 private:
  SortedColumnSieve(FilterOp op,
                    const void* start,
                    uint32_t size,
                    SqlValue val,
                    ColumnType type)
      : op_(op),
        data_start_(start),
        size_(size),
        val_(GetNumericTypeVariant(type, val)) {}
  const FilterOp op_;
  const void* data_start_;
  const uint32_t size_;
  // TODO(mayzner): make it agnostic to type.
  const std::optional<NumericValue> val_;
};

// Implementation of Filter for nullable unsorted column. Implements linear
// algorithm of filtering.
class NullableColumnSieve : public ColumnSieve {
 public:
  static base::StatusOr<std::unique_ptr<ColumnPropertySieve>>
  Create(FilterOp op, SqlValue val, const Column& column) {
    base::StatusOr<NullableStorageDataBounds> data_bounds =
        NullableStorageDataBounds::Create(column, val);
    if (!data_bounds.ok())
      return data_bounds.status();
    return std::unique_ptr<ColumnPropertySieve>(new NullableColumnSieve(
        op, data_bounds->bit_vector, data_bounds->data_start,
        data_bounds->bit_vector.CountSetBits(), val, column.col_type(),
        column.IsDense()));
  }

  void operator()(RowMap& rm, const ContiguousComparator& comp) override {
    if (op_ == FilterOp::kIsNull) {
      comp.IsNullForNullableSeriesComparison(rm, data_bitvector_);
      return;
    }
    if (op_ == FilterOp::kIsNotNull) {
      comp.IsNotNullForNullableSeriesComparison(rm, data_bitvector_);
      return;
    }
    // BitVector with matched data. For sparse columns the lenght of this
    // BitVector equals the count of set bits from data_bitvector_.
    BitVector filtered_data = Run(comp);

    if (!is_dense_) {
      PERFETTO_DCHECK(data_bitvector_.CountSetBits() == filtered_data.size());
      BitVector data_bv_copy = data_bitvector_.Copy();

      // This is Nullable trait sieve, so we need to remove null elements from
      // sparse data.
      data_bv_copy.UpdateSetBits(filtered_data);

      rm.Intersect(RowMap(std::move(data_bv_copy)));
      return;
    }

    PERFETTO_FATAL("Only sparse");
  }

 private:
  NullableColumnSieve(const FilterOp op,
                      const BitVector& bit_vector,
                      const void* start,
                      uint32_t size,
                      SqlValue val,
                      ColumnType type,
                      bool is_dense)
      : ColumnSieve(op, start, size, val, type),
        data_bitvector_(bit_vector),
        is_dense_(is_dense) {}
  const BitVector& data_bitvector_;
  bool is_dense_ = false;
};

}  // namespace

base::StatusOr<std::unique_ptr<ColumnPropertySieve>>
DecideFilter(const Column& column, SqlValue val, FilterOp op) {
  std::unique_ptr<ColumnPropertySieve> filter;

  // Filters for sorted columns.
  if (column.IsSorted()) {
    if (column.IsNullable())
      return SortedColumnSieve::Create(op, val, column);
  }

  // Filters for nullable columns.
  if (column.IsNullable()) {
    return NullableColumnSieve::Create(op, val, column);
  }

  // Filter for nonnullable columns.
  return ColumnSieve::Create(op, val, column);
}

}  // namespace filtering
}  // namespace trace_processor
}  // namespace perfetto

// IterateSetBits
