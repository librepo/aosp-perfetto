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

Filter::~Filter() = default;
SerialComparator::~SerialComparator() = default;

std::pair<uint32_t, uint32_t> NumericComparator::FindValInSeries(const void*,
                                                                 uint32_t) {
  return {1, 2};
}

void NumericComparator::FastSeriesComparison(const void* start,
                                             uint32_t num_elements,
                                             BitVector::Builder& builder) {
  if (!val_.has_value()) {
    builder.Skip(num_elements);
    return;
  }
  std::visit(
      [this, start, num_elements, &builder](auto val) {
        using T = decltype(val);
        auto* typed_start = static_cast<const T*>(start);
        this->TypedInternalFastPath(typed_start, num_elements, builder);
      },
      *val_);
}

void NumericComparator::SlowSeriesComparison(const void* start,
                                             uint32_t num_elements,
                                             BitVector::Builder& builder) {
  if (!val_.has_value()) {
    builder.Skip(num_elements);
    return;
  }
  std::visit(
      [this, start, num_elements, &builder](auto val) {
        using T = decltype(val);
        auto* typed_start = static_cast<const T*>(start);
        this->TypedInternalSlowPath(typed_start, num_elements, builder);
      },
      *val_);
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

LinearFilter::LinearFilter(const void* start,
                           uint32_t size,
                           SqlValue val,
                           ColumnType type,
                           std::unique_ptr<SerialComparator> comparator)
    : next_el_(start),
      size_(size),
      val_(GetNumericTypeVariant(type, val)),
      comparator_(std::move(comparator)){};

BitVector LinearFilter::operator()() {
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
