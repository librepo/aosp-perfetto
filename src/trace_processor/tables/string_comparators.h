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

#ifndef SRC_TRACE_PROCESSOR_TABLES_STRING_COMPARATORS_H_
#define SRC_TRACE_PROCESSOR_TABLES_STRING_COMPARATORS_H_

#include <variant>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/db/column.h"
#include "src/trace_processor/tables/comparators.h"
#include "src/trace_processor/tables/slice_tables.h"

namespace perfetto {
namespace trace_processor {
namespace filter_v2 {

class StringGreater {
 public:
  StringGreater(const StringPool& pool, StringPool::Id val_id)
      : pool_(pool), lhs_val_(pool.Get(val_id)) {}
  bool operator()(StringPool::Id rhs) {
    return std::greater<NullTermStringView>()(lhs_val_, pool_.Get(rhs));
  }

 protected:
  const StringPool& pool_;
  const NullTermStringView lhs_val_;
};

class StringGreaterEqual : public StringGreater {
  using StringGreater::StringGreater;

 public:
  bool operator()(StringPool::Id rhs) {
    return std::greater_equal<NullTermStringView>()(lhs_val_, pool_.Get(rhs));
  }
};

class StringLess : public StringGreater {
  using StringGreater::StringGreater;

 public:
  bool operator()(StringPool::Id rhs) {
    return std::less<NullTermStringView>()(lhs_val_, pool_.Get(rhs));
  }
};

class StringLessEqual : public StringGreater {
  using StringGreater::StringGreater;

 public:
  bool operator()(StringPool::Id rhs) {
    return std::less_equal<NullTermStringView>()(lhs_val_, pool_.Get(rhs));
  }
};

class StringEqualTo {
 public:
  StringEqualTo(const StringPool&, StringPool::Id val_id) : val_id_(val_id) {}
  bool operator()(StringPool::Id rhs) {
    return std::equal_to<StringPool::Id>()(val_id_, rhs);
  }

 protected:
  const StringPool::Id val_id_;
};

class StringNotEqualTo : private StringEqualTo {
  using StringEqualTo::StringEqualTo;

 public:
  bool operator()(StringPool::Id rhs) {
    return std::not_equal_to<StringPool::Id>()(val_id_, rhs);
  }
};

class StringGlob : private StringEqualTo {
  using StringEqualTo::StringEqualTo;

 public:
  bool operator()(StringPool::Id) {
    PERFETTO_FATAL("TODO: Glob support not implemented");
  }
};

// Using the fact that binary operators in std are operators() of classes, we
// can wrap those classes in variants and use them for std::visit in
// SerialComparators. This helps prevent excess templating and switches.
using StringOpVariant = std::variant<StringGreater,
                                     StringGreaterEqual,
                                     StringLess,
                                     StringLessEqual,
                                     StringEqualTo,
                                     StringNotEqualTo,
                                     StringGlob>;

// Fetch string binary comparator class based on FilterOp. Can be used in
// std::visit for comparison.
inline StringOpVariant GetStringOpVariant(FilterOp op,
                                          const StringPool& pool,
                                          StringPool::Id lhs) {
  switch (op) {
    case FilterOp::kEq:
      return StringOpVariant(StringEqualTo(pool, lhs));
    case FilterOp::kNe:
      return StringOpVariant(StringNotEqualTo(pool, lhs));
    case FilterOp::kGe:
      return StringOpVariant(StringGreaterEqual(pool, lhs));
    case FilterOp::kGt:
      return StringOpVariant(StringGreater(pool, lhs));
    case FilterOp::kLe:
      return StringOpVariant(StringLessEqual(pool, lhs));
    case FilterOp::kLt:
      return StringOpVariant(StringLess(pool, lhs));
    case FilterOp::kGlob:
      return StringOpVariant(StringGlob(pool, lhs));
    case FilterOp::kIsNotNull:
    case FilterOp::kIsNull:
      PERFETTO_FATAL("Can only filter values");
  }
}

// Implements functions responsible for efficient serial comparison of numeric
// values to one provided value.
class StringComparator : public SerialComparator {
 public:
  StringComparator(const StringPool& pool, StringPool::Id lhs, FilterOp op)
      : atom_comparator_(GetStringOpVariant(op, pool, lhs)), op_(op) {}

  // Performance efficient comparison. Saves comparison results as BitVector
  // words.
  void FastSeriesComparison(const void* data_start,
                            uint32_t num_elements,
                            BitVector::Builder&) override;

  // Performance inefficient comparison. Should be used only for comparing
  // series (or part of series) which can't be saved as BitVector words. Usually
  // used for front (bits until word boundary) and back (bits until full) of
  // series.
  void SlowSeriesComparison(const void* data_start,
                            uint32_t num_elements,
                            BitVector::Builder&) override;

  // Algorithm for sorted comparison. Based on binary search.
  void SortedSeriesComparison(const void* data_start,
                              uint32_t num_elements,
                              RowMap& rm) override;

 private:
  // std::distance to std::upper_bound from start. Implemented this way to
  // prevent templating.
  inline uint32_t DistanceToUpperBound(const void* start,
                                       uint32_t num_elements);

  // std::distance to std::lower_bound from start. Implemented this way to
  // prevent templating.
  inline uint32_t DistanceToLowerBound(const void* start,
                                       uint32_t num_elements);

  const StringOpVariant atom_comparator_;
  FilterOp op_;
};

}  // namespace filter_v2
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_STRING_COMPARATORS_H_
