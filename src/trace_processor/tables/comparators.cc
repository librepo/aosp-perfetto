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

#include "src/trace_processor/tables/comparators.h"

#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {
SerialComparator::~SerialComparator() = default;

// Responsible for invoking templated version of FastPathComparison.
void NumericComparator::FastSeriesComparison(const void* start,
                                             uint32_t num_elements,
                                             BitVector::Builder& builder) {
  // If the value is invalid we should just ignore those elements.
  if (!val_.has_value()) {
    builder.Skip(num_elements);
    return;
  }
  std::visit(
      [this, start, num_elements, &builder](auto val) {
        using T = decltype(val);
        auto* typed_start = static_cast<const T*>(start);
        this->TypedFastPathComparison(typed_start, num_elements, builder);
      },
      *val_);
}

// Responsible for invoking templated version of SlowPathComparison.
void NumericComparator::SlowSeriesComparison(const void* start,
                                             uint32_t num_elements,
                                             BitVector::Builder& builder) {
  // If the value is invalid we should just ignore those elements.
  if (!val_.has_value()) {
    builder.Skip(num_elements);
    return;
  }

  std::visit(
      [this, start, num_elements, &builder](auto val) {
        using T = decltype(val);
        auto* typed_start = static_cast<const T*>(start);
        this->TypedSlowPathComparison(typed_start, num_elements, builder);
      },
      *val_);
}

// As we don't template those functions, we need to use std::visitor to type
// `start`, hence this wrapping.
uint32_t NumericComparator::DistanceToUpperBound(const void* start,
                                                 uint32_t num_elements) {
  return std::visit(
      [start, num_elements](auto val) {
        using T = decltype(val);
        const T* typed_start = static_cast<const T*>(start);
        auto upper =
            std::upper_bound(typed_start, typed_start + num_elements, val);
        return static_cast<uint32_t>(std::distance(typed_start, upper));
      },
      *val_);
}

// As we don't template those functions, we need to use std::visitor to type
// `start`, hence this wrapping.
uint32_t NumericComparator::DistanceToLowerBound(const void* start,
                                                 uint32_t num_elements) {
  return std::visit(
      [start, num_elements](auto val) {
        using T = decltype(val);
        const T* typed_start = static_cast<const T*>(start);
        auto upper =
            std::lower_bound(typed_start, typed_start + num_elements, val);
        return static_cast<uint32_t>(std::distance(typed_start, upper));
      },
      *val_);
}

void NumericComparator::SortedSeriesComparison(const void* start,
                                               uint32_t num_elements,
                                               RowMap& rm) {
  switch (op_) {
    case FilterOp::kEq: {
      uint32_t beg = DistanceToLowerBound(start, num_elements);
      uint32_t end = DistanceToUpperBound(start, num_elements);
      rm.Intersect(beg, end);
      return;
    }
    case FilterOp::kLe: {
      uint32_t end = DistanceToUpperBound(start, num_elements);
      rm.Intersect(0, end);
      return;
    }
    case FilterOp::kLt: {
      uint32_t end = DistanceToLowerBound(start, num_elements);
      rm.Intersect(0, end);
      return;
    }
    case FilterOp::kGe: {
      uint32_t beg = DistanceToLowerBound(start, num_elements);
      rm.Intersect(beg, num_elements);
      return;
    }
    case FilterOp::kGt: {
      uint32_t beg = DistanceToUpperBound(start, num_elements);
      rm.Intersect(beg, num_elements);
      return;
    }
    case FilterOp::kNe:
    case FilterOp::kIsNull:
    case FilterOp::kIsNotNull:
    case FilterOp::kGlob:
      break;
  }
  return;
}

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto
