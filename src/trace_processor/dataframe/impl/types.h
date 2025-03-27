/*
 * Copyright (C) 2025 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_DATAFRAME_IMPL_TYPES_H_
#define SRC_TRACE_PROCESSOR_DATAFRAME_IMPL_TYPES_H_

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <variant>

#include "perfetto/base/logging.h"
#include "src/trace_processor/dataframe/impl/slab.h"
#include "src/trace_processor/dataframe/specs.h"
#include "src/trace_processor/dataframe/type_set.h"

namespace perfetto::trace_processor::dataframe::impl {

static constexpr uint32_t kMaxFilters = 16;

// Type categories for column content and operations.
// These define which operations can be applied to which content types.

// Set of content types that aren't string-based.
using NonStringContent = TypeSet<Id>;

// Set of operations applicable to non-null values.
using NonNullOp = TypeSet<Eq>;

// Set of operations applicable to non-string values.
using NonStringOp = TypeSet<Eq>;

// Set of operations applicable to ranges.
using RangeOp = TypeSet<Eq>;

// Indicates an operation applies to both bounds of a range.
struct BothBounds {};
using BoundModifier = TypeSet<BothBounds>;

// Represents a range where both bounds are equal (point value).
struct EqualRange {};
using EqualRangeLowerBoundUpperBound = TypeSet<EqualRange>;

// Storage implementation for column data. Provides physical storage
// for different types of column content.
class Storage {
 public:
  // Storage representation for Id columns.
  struct Id {
    uint32_t size;  // Number of rows in the column
  };

  explicit Storage(Storage::Id data) : data_(data) {}

  // Type-safe access to storage with unchecked variant access.
  template <typename T>
  auto& unchecked_get() {
    using U = Content::VariantTypeAtIndex<T, Variant>;
    return base::unchecked_get<U>(data_);
  }

  template <typename T>
  const auto& unchecked_get() const {
    using U = Content::VariantTypeAtIndex<T, Variant>;
    return base::unchecked_get<U>(data_);
  }

  // Get raw pointer to storage data for a specific type.
  template <typename T>
  auto* unchecked_data() {
    return unchecked_get<T>().data();
  }

  template <typename T>
  const auto* unchecked_data() const {
    return unchecked_get<T>().data();
  }

 private:
  // Variant containing all possible storage representations.
  using Variant = std::variant<Id>;
  Variant data_;
};

// Provides overlay data for columns with special properties (e.g. nullability).
class Overlay {
 private:
  template <typename T>
  static constexpr uint32_t TypeIndex() {
    return base::variant_index<Variant, T>();
  }

 public:
  // No overlay data (for columns with default properties).
  struct NoOverlay {};

  Overlay(NoOverlay n) : data_(n) {}

  // Type-safe unchecked access to variant data.
  template <typename T>
  T& uget() {
    return base::unchecked_get<T>(data_);
  }

  template <typename T>
  const T& uget() const {
    return base::unchecked_get<T>(data_);
  }

 private:
  // Variant containing all possible overlay types.
  using Variant = std::variant<NoOverlay>;
  Variant data_;
};

// Combines column specification with storage implementation.
// Represents a complete column in the dataframe.
struct Column {
  ColumnSpec spec;  // Column specifications (name, type, etc.)
  Storage storage;  // Physical storage for column data
  Overlay overlay;  // Optional overlay data for special properties
};

// Handle for referring to a filter value during query execution.
struct FilterValueHandle {
  uint32_t index;  // Index into the filter value array
};

// Result of casting a filter value for comparison during query execution.
struct CastFilterValueResult {
  enum Validity : uint8_t {
    kValid,
    kAllMatch,
    kNoneMatch,
  };
  // Cast value for Id columns.
  struct Id {
    uint32_t value;
  };

  // Variant of all possible cast value types.
  using Value = std::variant<Id>;
  Value value;

  // Status of the casting result.
  Validity validity;
};

// Represents a contiguous range of indices [b, e).
// Used for efficient representation of sequential row indices.
struct Range {
 public:
  Range(uint32_t b, uint32_t e) : b_(b), e_(e) {}

  void set_begin(uint32_t b) {
    PERFETTO_DCHECK(b >= b_ && b <= e_);
    b_ = b;
  }
  void set_end(uint32_t e) {
    PERFETTO_DCHECK(e >= b_ && e <= e_);
    e_ = e;
  }

  uint32_t begin() const { return b_; }
  uint32_t end() const { return e_; }

  // Get the number of elements in the range.
  size_t size() const { return e_ - b_; }

 private:
  uint32_t b_;  // Beginning index (inclusive)
  uint32_t e_;  // Ending index (exclusive)
};
static_assert(std::is_trivially_copyable_v<Range>);
static_assert(std::is_trivially_destructible_v<Range>);
static_assert(sizeof(Range) == 8);

// A slab of memory enhanced with pointers which allow choosing how much and
// which part of the slab to use.
//
// Note that this class *owns* the slab and will free it when it goes out of
// scope.
template <typename T, size_t kAlignment = Slab<T>::kAlignment>
struct SlabSegment {
 public:
  // Creates a SlabSegment which by default uses the entire slab.
  explicit SlabSegment(Slab<T, kAlignment> slab)
      : slab_(slab), b_(slab.data()), e_(slab.data() + slab.size()) {}

  const T* begin() const { return b_; }
  const T* end() const { return e_; }

  T* begin() { return b_; }
  T* end() { return e_; }

  void set_begin(T* b) {
    PERFETTO_DCHECK(b >= b_ && b <= e_);
    b_ = b;
  }
  void set_end(T* e) {
    PERFETTO_DCHECK(e >= b_ && e <= e_);
    e_ = e;
  }

  size_t size() const { return e_ - b_; }

 private:
  Slab<T, kAlignment> slab_;
  T* b_;
  T* e_;
};

}  // namespace perfetto::trace_processor::dataframe::impl

#endif  // SRC_TRACE_PROCESSOR_DATAFRAME_IMPL_TYPES_H_
