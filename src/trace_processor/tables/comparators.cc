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

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

// IterateSetBits
