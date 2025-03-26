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
#include <variant>

#include "src/trace_processor/dataframe/specs.h"
#include "src/trace_processor/dataframe/type_set.h"

namespace perfetto::trace_processor::dataframe::impl {

// Type categories for column content and operations.
// These define which operations can be applied to which content types.

// Set of content types that aren't string-based.
using NonStringContent = TypeSet<IndexAsValue>;

// Set of content types that are numeric in nature.
using NumericContent = TypeSet<IndexAsValue>;

// Set of operations applicable to non-null values.
using NonNullOp = TypeSet<Eq>;

// Set of operations applicable to non-string values.
using NonStringOp = TypeSet<Eq>;

// Set of operations applicable to ranges.
using RangeOp = TypeSet<Eq>;

// Modifiers for range operations.

// Indicates an operation applies to both bounds of a range.
struct Both {};
using BoundModifier = TypeSet<Both>;

// Represents a range where both bounds are equal (point value).
struct EqualRange {};
using EqLbUb = TypeSet<EqualRange>;

// Storage implementation for column data. Provides physical storage
// for different types of column content.
class Storage {
 public:
  // Storage representation for IndexAsValue columns.
  struct IndexAsValue {
    uint32_t size;  // Number of rows in the column
  };

  explicit Storage(Storage::IndexAsValue data) : data_(data) {}

  // Type-safe access to storage with unchecked variant access.
  template <typename T>
  auto& uget() {
    using U = Content::VariantTypeAtIndex<T, Variant>;
    return base::unchecked_get<U>(data_);
  }

  template <typename T>
  const auto& uget() const {
    using U = Content::VariantTypeAtIndex<T, Variant>;
    return base::unchecked_get<U>(data_);
  }

  // Get raw pointer to storage data for a specific type.
  template <typename T>
  auto* udata() {
    return uget<T>().data();
  }

  template <typename T>
  const auto* udata() const {
    return uget<T>().data();
  }

 private:
  // Variant containing all possible storage representations.
  using Variant = std::variant<IndexAsValue>;
  Variant data_;
};

// Provides overlay data for columns with special properties like
// nullability or string dictionaries.
class Overlay {
 private:
  template <typename T>
  static constexpr uint32_t TypeIndex() {
    return base::variant_index<Variant, T>();
  }

 public:
  // No overlay data (for columns with default properties).
  struct None {};

  Overlay(None n) : data_(n) {}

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
  using Variant = std::variant<None>;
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

// Result of coercing a filter value for comparison during query execution.
struct CoercedResult {
  // Coerced value for IndexAsValue columns.
  struct IndexAsValue {
    uint32_t value;
  };

  // Variant of all possible coerced value types.
  using Value = std::variant<IndexAsValue>;
  Value value;

  // Status of the coercion result.
  enum { kValid, kAllMatch, kNoneMatch } valid;
};

// Represents a contiguous range of indices [b, e).
// Used for efficient representation of sequential row indices.
struct Range {
  uint32_t b;  // Beginning index (inclusive)
  uint32_t e;  // Ending index (exclusive)

  // Get the number of elements in the range.
  size_t size() const { return e - b; }
};

}  // namespace perfetto::trace_processor::dataframe::impl

#endif  // SRC_TRACE_PROCESSOR_DATAFRAME_IMPL_TYPES_H_
