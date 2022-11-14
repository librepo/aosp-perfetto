/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_DB_FILTERING_CORE_H_
#define SRC_TRACE_PROCESSOR_DB_FILTERING_CORE_H_

#include <functional>

#include "src/trace_processor/db/column_storage_overlay.h"

namespace perfetto {
namespace trace_processor {
namespace filtering {

enum ComparativeOp {
  kEq,
  kNe,
  kGt,
  kLt,
  kGe,
  kLe,
  kMax,
};

template <typename T, ComparativeOp op>
struct Comparator;

template <typename T>
struct Comparator<T, ComparativeOp::kEq> : public std::equal_to<T> {};

template <typename T>
struct Comparator<T, ComparativeOp::kLe> : public std::less_equal<T> {};

template <typename T>
struct Comparator<T, ComparativeOp::kGe> : public std::greater_equal<T> {};

template <typename T>
struct Comparator<T, ComparativeOp::kNe> : public std::not_equal_to<T> {};

template <typename T>
struct Comparator<T, ComparativeOp::kLt> : public std::less<T> {};

template <typename T>
struct Comparator<T, ComparativeOp::kGt> : public std::greater<T> {};

}  // namespace filtering

// Represents the possible filter operations on a column.
enum class FilterOp {
  kEq = filtering::ComparativeOp::kEq,
  kNe = filtering::ComparativeOp::kNe,
  kGt = filtering::ComparativeOp::kGt,
  kLt = filtering::ComparativeOp::kLt,
  kGe = filtering::ComparativeOp::kGe,
  kLe = filtering::ComparativeOp::kLe,
  kIsNull,
  kIsNotNull,
};

using OverlaySelector = ColumnStorageOverlay::SelectorMode;
using ResultMode = RowMap::Mode;

static constexpr RowMap::Mode kRange = RowMap::Mode::kRange;
static constexpr RowMap::Mode kBitVector = RowMap::Mode::kBitVector;
static constexpr RowMap::Mode kIndexVector = RowMap::Mode::kIndexVector;

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_FILTERING_CORE_H_
