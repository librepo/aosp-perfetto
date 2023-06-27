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

#include "src/trace_processor/db/storage/string_storage.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/containers/row_map.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/db/storage/types.h"

#include "src/trace_processor/util/glob.h"

namespace perfetto {
namespace trace_processor {
namespace storage {

namespace {
using Range = RowMap::Range;

// "Virtual" struct that should be overwritten by comparators that compare the
// string values for result, i.e kGe or kLt.
struct CompareStrings {
  CompareStrings(const StringPool* pool, StringPool::Id val_id)
      : pool_(pool), val_(pool->Get(val_id)) {}
  const StringPool* pool_;
  const NullTermStringView val_;
};

// "Virtual" struct that should be overwritten by comparators that compare the
// id values for result, i.e kEq.
struct CompareIds {
  const StringPool::Id val_id_;
};

struct Greater final : CompareStrings {
  bool operator()(StringPool::Id rhs) const {
    return std::greater<NullTermStringView>()(pool_->Get(rhs), val_);
  }
};

struct GreaterEqual final : CompareStrings {
  bool operator()(StringPool::Id rhs) const {
    return std::greater_equal<NullTermStringView>()(pool_->Get(rhs), val_);
  }
};

struct Less final : CompareStrings {
  bool operator()(StringPool::Id rhs) const {
    return std::less<NullTermStringView>()(pool_->Get(rhs), val_);
  }
};

struct LessEqual final : CompareStrings {
  bool operator()(StringPool::Id rhs) const {
    return std::less_equal<NullTermStringView>()(pool_->Get(rhs), val_);
  }
};

struct Equal final : CompareIds {
  bool operator()(StringPool::Id rhs) const {
    return rhs != StringPool::Id::Null() &&
           std::equal_to<StringPool::Id>()(rhs, val_id_);
  }
};

struct NotEqual final : CompareIds {
  bool operator()(StringPool::Id rhs) {
    return rhs != StringPool::Id::Null() &&
           std::not_equal_to<StringPool::Id>()(rhs, val_id_);
  }
};

struct Glob {
  Glob(StringPool* pool, base::StringView pattern)
      : pool_(pool), matcher_(util::GlobMatcher::FromPattern(pattern)) {}
  bool operator()(StringPool::Id rhs) {
    base::StringView v = pool_->Get(rhs);
    return v.data() != nullptr && matcher_.Matches(v);
  }

  StringPool* pool_;
  util::GlobMatcher matcher_;
};

struct IsNull {
  bool operator()(StringPool::Id rhs) const {
    return rhs == StringPool::Id::Null();
  }
};

struct IsNotNull {
  bool operator()(StringPool::Id rhs) const {
    return rhs != StringPool::Id::Null();
  }
};

template <typename Comparator>
void LinearSearchWithComparator(const StringPool::Id* string_ids,
                                Comparator comparator,
                                BitVector::Builder& builder) {
  // Slow path: we compare <64 elements and append to get us to a word
  // boundary.
  const StringPool::Id* cur_val = string_ids;
  uint32_t front_elements = builder.BitsUntilWordBoundaryOrFull();
  for (uint32_t i = 0; i < front_elements; ++i, ++cur_val) {
    builder.Append(comparator(*cur_val));
  }

  // Fast path: we compare as many groups of 64 elements as we can.
  // This should be very easy for the compiler to auto-vectorize.
  uint32_t fast_path_elements = builder.BitsInCompleteWordsUntilFull();
  for (uint32_t i = 0; i < fast_path_elements; i += BitVector::kBitsInWord) {
    uint64_t word = 0;
    // This part should be optimised by SIMD and is expected to be fast.
    for (uint32_t k = 0; k < BitVector::kBitsInWord; ++k, ++cur_val) {
      bool comp_result = comparator(*cur_val);
      word |= static_cast<uint64_t>(comp_result) << k;
    }
    builder.AppendWord(word);
  }

  // Slow path: we compare <64 elements and append to fill the Builder.
  uint32_t back_elements = builder.BitsUntilFull();
  for (uint32_t i = 0; i < back_elements; ++i, ++cur_val) {
    builder.Append(comparator(*cur_val));
  }
}

template <typename Comparator>
void IndexSearchWithComparator(const StringPool::Id* string_ids,
                               const uint32_t* indices,
                               Comparator comparator,
                               BitVector::Builder& builder) {
  // Fast path: we compare as many groups of 64 elements as we can.
  // This should be very easy for the compiler to auto-vectorize.
  const uint32_t* cur_idx = indices;
  uint32_t fast_path_elements = builder.BitsInCompleteWordsUntilFull();
  for (uint32_t i = 0; i < fast_path_elements; i += BitVector::kBitsInWord) {
    uint64_t word = 0;
    // This part should be optimised by SIMD and is expected to be fast.
    for (uint32_t k = 0; k < BitVector::kBitsInWord; ++k, ++cur_idx) {
      bool comp_result = comparator(*(string_ids + *cur_idx));
      word |= static_cast<uint64_t>(comp_result) << k;
    }
    builder.AppendWord(word);
  }

  // Slow path: we compare <64 elements and append to fill the Builder.
  uint32_t back_elements = builder.BitsUntilFull();
  for (uint32_t i = 0; i < back_elements; ++i, ++cur_idx) {
    builder.Append(comparator(*(string_ids + *cur_idx)));
  }
}
}  // namespace

RangeOrBitVector StringStorage::Search(FilterOp op,
                                       SqlValue sql_val,
                                       RowMap::Range range) const {
  if (sql_val.is_null() &&
      (op != FilterOp::kIsNotNull && op != FilterOp::kIsNull)) {
    return RangeOrBitVector(Range());
  }
  StringPool::Id val =
      (op == FilterOp::kIsNull || op == FilterOp::kIsNotNull)
          ? StringPool::Id::Null()
          : string_pool_->InternString(base::StringView(sql_val.AsString()));
  const StringPool::Id* start = data_ + range.start;

  if (op == FilterOp::kGlob &&
      util::GlobMatcher::FromPattern(sql_val.AsString()).is_equality()) {
    op = FilterOp::kEq;
  }

  BitVector::Builder builder(range.end, range.start);
  CompareStrings comp_data{string_pool_, val};
  switch (op) {
    case FilterOp::kEq:
      LinearSearchWithComparator(start, Equal{val}, builder);
      break;
    case FilterOp::kNe:
      LinearSearchWithComparator(start, NotEqual{val}, builder);
      break;
    case FilterOp::kLe:
      LinearSearchWithComparator(start, LessEqual{comp_data}, builder);
      break;
    case FilterOp::kLt:
      LinearSearchWithComparator(start, Less{comp_data}, builder);
      break;
    case FilterOp::kGt:
      LinearSearchWithComparator(start, Greater{comp_data}, builder);
      break;
    case FilterOp::kGe:
      LinearSearchWithComparator(start, GreaterEqual{comp_data}, builder);
      break;
    case FilterOp::kGlob:
      LinearSearchWithComparator(start, Glob(string_pool_, sql_val.AsString()),
                                 builder);
      break;
    case FilterOp::kIsNull:
      LinearSearchWithComparator(start, IsNull(), builder);
      break;
    case FilterOp::kIsNotNull:
      LinearSearchWithComparator(start, IsNotNull(), builder);
  }

  return RangeOrBitVector(std::move(builder).Build());
}

RangeOrBitVector StringStorage::IndexSearch(FilterOp op,
                                            SqlValue sql_val,
                                            uint32_t* indices,
                                            uint32_t indices_size,
                                            bool) const {
  if (sql_val.is_null() &&
      (op != FilterOp::kIsNotNull && op != FilterOp::kIsNull)) {
    return RangeOrBitVector(Range());
  }
  StringPool::Id val =
      (op == FilterOp::kIsNull || op == FilterOp::kIsNotNull)
          ? StringPool::Id::Null()
          : string_pool_->InternString(base::StringView(sql_val.AsString()));
  const StringPool::Id* start = data_;

  BitVector::Builder builder(indices_size);

  CompareStrings string_comp{string_pool_, val};
  switch (op) {
    case FilterOp::kEq:
      IndexSearchWithComparator(start, indices, Equal{val}, builder);
      break;
    case FilterOp::kNe:
      IndexSearchWithComparator(start, indices, NotEqual{val}, builder);
      break;
    case FilterOp::kLe:
      IndexSearchWithComparator(start, indices, LessEqual{string_comp},
                                builder);
      break;
    case FilterOp::kLt:
      IndexSearchWithComparator(start, indices, Less{string_comp}, builder);
      break;
    case FilterOp::kGt:
      IndexSearchWithComparator(start, indices, Greater{string_comp}, builder);
      break;
    case FilterOp::kGe:
      IndexSearchWithComparator(start, indices, GreaterEqual{string_comp},
                                builder);
      break;
    case FilterOp::kGlob:
      IndexSearchWithComparator(
          start, indices, Glob(string_pool_, sql_val.AsString()), builder);
      break;
    case FilterOp::kIsNull:
      IndexSearchWithComparator(start, indices, IsNull(), builder);
      break;
    case FilterOp::kIsNotNull:
      IndexSearchWithComparator(start, indices, IsNotNull(), builder);
      break;
  }

  return RangeOrBitVector(std::move(builder).Build());
}

RowMap::Range StringStorage::BinarySearchExtrinsic(FilterOp,
                                                   SqlValue,
                                                   uint32_t*,
                                                   uint32_t) const {
  PERFETTO_FATAL("Not implemented");
}
void StringStorage::StableSort(uint32_t* indices, uint32_t indices_size) const {
  std::stable_sort(
      indices, indices + indices_size, [this](uint32_t a_idx, uint32_t b_idx) {
        StringPool::Id first_val = data_[a_idx];
        StringPool::Id second_val = data_[b_idx];
        return std::less<NullTermStringView>()(string_pool_->Get(first_val),
                                               string_pool_->Get(second_val));
      });
}

void StringStorage::Sort(uint32_t* indices, uint32_t indices_size) const {
  std::sort(indices, indices + indices_size,
            [this](uint32_t a_idx, uint32_t b_idx) {
              StringPool::Id first_val = data_[a_idx];
              StringPool::Id second_val = data_[b_idx];
              return std::less<NullTermStringView>()(
                  string_pool_->Get(first_val), string_pool_->Get(second_val));
            });
}

}  // namespace storage
}  // namespace trace_processor
}  // namespace perfetto
