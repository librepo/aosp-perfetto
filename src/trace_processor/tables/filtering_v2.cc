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

#include "src/trace_processor/tables/filtering_v2.h"

#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

ColumnTypeVariant::Variant ColumnTypeVariant::get_variant(ColumnType type,
                                                          SqlValue val) {
  switch (type) {
    case ColumnType::kDouble:
      return val.AsDouble();
    case ColumnType::kInt64:
      return val.AsLong();
    case ColumnType::kInt32:
      if (val.AsLong() > std::numeric_limits<int32_t>::max())
        PERFETTO_FATAL("Too big value");
      return static_cast<int32_t>(val.AsLong());
    case ColumnType::kUint32:
      if (val.AsLong() > std::numeric_limits<uint32_t>::max())
        PERFETTO_FATAL("Too big value");
      return static_cast<uint32_t>(val.AsLong());
    case ColumnType::kString:
    case ColumnType::kDummy:
    case ColumnType::kId:
      PERFETTO_FATAL("Column type variants support only numeric types");
  }
}

void LinearFilter::IncrementNextElementBy(uint32_t increment_val) {
  std::visit(
      [this, increment_val](auto var) {
        const decltype(var)* typed_next_el =
            static_cast<const decltype(var)*>(next_el_);
        typed_next_el += increment_val;
        next_el_ = static_cast<const void*>(typed_next_el);
      },
      col_variant_.variant());
}

LinearFilter::LinearFilter(const void* start,
                           const void* end,
                           SqlValue val,
                           ColumnType type,
                           std::unique_ptr<Comparator> filter)
    : next_el_(start),
      end_(end),
      col_variant_(type, val),
      val_(col_variant_.value()),
      filter_(std::move(filter)){};

BitVector LinearFilter::Filter() {
  uint32_t builder_size = std::visit(
      [this](auto col_type) -> uint32_t {
        return static_cast<uint32_t>(
            static_cast<const decltype(col_type)*>(end_) -
            static_cast<const decltype(col_type)*>(next_el_));
      },
      col_variant_.variant());

  BitVector::Builder builder(builder_size);

  // Slow path: we compare <64 elements and append to get us to a word
  // boundary.
  uint32_t front_elements = builder.BitsUntilWordBoundaryOrFull();
  filter_->SlowPath(next_el_, front_elements, builder);
  IncrementNextElementBy(front_elements);

  // Fast path: we compare as many groups of 64 elements as we can.
  // This should be very easy for the compiler to auto-vectorize.
  uint32_t fast_path_elements = builder.BitsInCompleteWordsUntilFull();
  filter_->FastPath(next_el_, fast_path_elements, builder);
  IncrementNextElementBy(fast_path_elements);

  // Slow path: we compare <64 elements and append to fill the Builder.
  uint32_t back_elements = builder.BitsUntilFull();
  filter_->SlowPath(next_el_, back_elements, builder);

  return std::move(builder).Build();
}

void NumericComparator::FastPath(const void* start,
                                 uint32_t no_elements,
                                 BitVector::Builder& builder) {
  std::visit(
      [this, start, no_elements, &builder](auto col_type) {
        this->TypedInternalFastPath<decltype(col_type)>(start, no_elements,
                                                        builder);
      },
      col_var_.variant());
}

void NumericComparator::SlowPath(const void* start,
                                 uint32_t no_elements,
                                 BitVector::Builder& builder) {
  std::visit(
      [this, start, no_elements, &builder](auto col_type) {
        this->TypedInternalSlowPath<decltype(col_type)>(start, no_elements,
                                                        builder);
      },
      col_var_.variant());
}

// template <typename T>
// BitVector Filter(const T* start, const T* end, FilterOp op, T val) {
//   PERFETTO_DCHECK(start <= end);

//   static constexpr uint8_t kBitsInWord = 64;

//   BitVector::Builder builder(static_cast<uint32_t>(end - start));
//   const Comparator<T, FilterOp::kEq> comp(val);

//   // Slow path: we compare <64 elements and append to get us to a word
//   // boundary.
//   uint32_t bits_until_fast_path = builder.BitsUntilWordBoundaryOrFull();
//   for (uint32_t i = 0; i < bits_until_fast_path; ++i) {
//     builder.Append(comp(start[i]));
//   }

//   // Fast path: we compare as many groups of 64 elements as we can.
//   // This should be very easy for the compiler to auto-vectorize.
//   const T* fast_path_ptr = start + bits_until_fast_path;
//   uint32_t bits_in_fast_path = builder.BitsInCompleteWordsUntilFull();
//   for (uint32_t i = 0; i < bits_in_fast_path; i += kBitsInWord) {
//     uint64_t word = 0;
//     for (uint32_t k = 0; k < kBitsInWord; ++k) {
//       bool compared = comp(fast_path_ptr[i + k]);
//       word |= static_cast<uint64_t>(compared) << k;
//     }
//     builder.AppendWord(word);
//   }

//   // Slow path: we compare <64 elements and append to fill the Builder.
//   const T* fill_ptr = fast_path_ptr + bits_in_fast_path;
//   uint32_t bits_until_full = builder.BitsUntilFull();
//   for (uint32_t i = 0; i < bits_until_full; ++i) {
//     builder.Append(comp(fill_ptr[i]));
//   }
//   return std::move(builder).Build();
// }

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

// IterateSetBits
