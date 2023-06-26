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

struct CompareStrings {
  CompareStrings(const StringPool* pool, StringPool::Id val_id)
      : pool_(pool), val_(pool->Get(val_id)) {}
  const StringPool* pool_;
  const NullTermStringView val_;
};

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
  Glob(const StringPool* pool, base::StringView pattern)
      : pool_(pool),
        matcher_(util::GlobMatcher::FromPattern(base::StringView(pattern))) {}
  bool operator()(StringPool::Id rhs) {
    base::StringView v = pool_->Get(rhs);
    return v.data() != nullptr && matcher_.Matches(v);
  }

  const StringPool* pool_;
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
BitVector LinearSearchWithComparator(const StringPool::Id* string_ids,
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
  return std::move(builder).Build();
}

template <typename Comparator>
BitVector IndexSearchWithComparator(const StringPool::Id* string_ids,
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
  return std::move(builder).Build();
}
}  // namespace

RangeOrBitVector StringStorage::Search(FilterOp op,
                                       SqlValue value,
                                       RowMap::Range range) const {
  if (!is_sorted_ || op == FilterOp::kGlob) {
    return RangeOrBitVector(LinearSearch(op, value, range));
  }

  if (op != FilterOp::kNe)
    return RangeOrBitVector(BinarySearchIntrinsic(op, value, range));

  Range range_equal = BinarySearchIntrinsic(FilterOp::kEq, value, range);

  BitVector bv_res(range_equal.start, true);
  bv_res.Resize(range_equal.end, false);
  bv_res.Resize(size_, true);

  return RangeOrBitVector(std::move(bv_res));
}

RangeOrBitVector StringStorage::IndexSearch(FilterOp op,
                                            SqlValue value,
                                            uint32_t* indices,
                                            uint32_t indices_count,
                                            bool) const {
  return RangeOrBitVector(
      IndexSearchInternal(op, value, indices, indices_count));
}

BitVector StringStorage::LinearSearch(FilterOp op,
                                      SqlValue sql_val,
                                      RowMap::Range range) const {
  if (sql_val.is_null() &&
      (op != FilterOp::kIsNotNull && op != FilterOp::kIsNull)) {
    return BitVector(size(), false);
  }
  StringPool::Id val =
      (op == FilterOp::kIsNull || op == FilterOp::kIsNotNull)
          ? StringPool::Id::Null()
          : string_pool_->InternString(base::StringView(sql_val.AsString()));
  const StringPool::Id* start = data_ + range.start;

  BitVector::Builder builder(range.end);
  builder.Skip(range.start);

  CompareStrings comp_data{string_pool_, val};
  switch (op) {
    case FilterOp::kEq:
      return LinearSearchWithComparator(start, Equal{val}, builder);
    case FilterOp::kNe:
      return LinearSearchWithComparator(start, NotEqual{val}, builder);
    case FilterOp::kLe:
      return LinearSearchWithComparator(start, LessEqual{comp_data}, builder);
    case FilterOp::kLt:
      return LinearSearchWithComparator(start, Less{comp_data}, builder);
    case FilterOp::kGt:
      return LinearSearchWithComparator(start, Greater{comp_data}, builder);
    case FilterOp::kGe:
      return LinearSearchWithComparator(start, GreaterEqual{comp_data},
                                        builder);
    case FilterOp::kGlob:
      return LinearSearchWithComparator(
          start, Glob(string_pool_, sql_val.AsString()), builder);
    case FilterOp::kIsNull:
      return LinearSearchWithComparator(start, IsNull(), builder);
    case FilterOp::kIsNotNull:
      return LinearSearchWithComparator(start, IsNotNull(), builder);
  }

  return std::move(builder).Build();
}

BitVector StringStorage::IndexSearchInternal(FilterOp op,
                                             SqlValue sql_val,
                                             uint32_t* indices,
                                             uint32_t indices_size) const {
  if (sql_val.is_null() &&
      (op != FilterOp::kIsNotNull && op != FilterOp::kIsNull)) {
    return BitVector(size(), false);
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
      return IndexSearchWithComparator(start, indices, Equal{val}, builder);
    case FilterOp::kNe:
      return IndexSearchWithComparator(start, indices, NotEqual{val}, builder);
    case FilterOp::kLe:
      return IndexSearchWithComparator(start, indices, LessEqual{string_comp},
                                       builder);
    case FilterOp::kLt:
      return IndexSearchWithComparator(start, indices, Less{string_comp},
                                       builder);
    case FilterOp::kGt:
      return IndexSearchWithComparator(start, indices, Greater{string_comp},
                                       builder);
    case FilterOp::kGe:
      return IndexSearchWithComparator(start, indices,
                                       GreaterEqual{string_comp}, builder);
    case FilterOp::kGlob:
      return IndexSearchWithComparator(
          start, indices, Glob(string_pool_, sql_val.AsString()), builder);
    case FilterOp::kIsNull:
      return IndexSearchWithComparator(start, indices, IsNull(), builder);
    case FilterOp::kIsNotNull:
      return IndexSearchWithComparator(start, indices, IsNotNull(), builder);
  }

  return std::move(builder).Build();
}

uint32_t StringStorage::LowerBoundIntrinsic(const StringPool::Id* data,
                                            StringPool::Id id,
                                            RowMap::Range search_range) const {
  auto lower =
      std::lower_bound(data + search_range.start, data + search_range.end, id,
                       [this](StringPool::Id i, StringPool::Id val) {
                         return std::less<NullTermStringView>()(
                             string_pool_->Get(i), string_pool_->Get(val));
                       });
  return static_cast<uint32_t>(std::distance(data, lower));
}

uint32_t StringStorage::UpperBoundIntrinsic(const StringPool::Id* data,
                                            StringPool::Id id,
                                            RowMap::Range search_range) const {
  auto upper =
      std::upper_bound(data + search_range.start, data + search_range.end, id,
                       [this](StringPool::Id val, StringPool::Id i) {
                         return std::greater<NullTermStringView>()(
                             string_pool_->Get(i), string_pool_->Get(val));
                       });
  return static_cast<uint32_t>(std::distance(data, upper));
}

RowMap::Range StringStorage::BinarySearchIntrinsic(FilterOp op,
                                                   SqlValue sql_val,
                                                   Range range) const {
  if (sql_val.is_null() &&
      (op != FilterOp::kIsNotNull && op != FilterOp::kIsNull)) {
    return Range();
  }
  StringPool::Id val =
      (op == FilterOp::kIsNull || op == FilterOp::kIsNotNull)
          ? StringPool::Id::Null()
          : string_pool_->InternString(base::StringView(sql_val.AsString()));

  switch (op) {
    case FilterOp::kEq:
      return RowMap::Range(LowerBoundIntrinsic(data_, val, range),
                           UpperBoundIntrinsic(data_, val, range));
    case FilterOp::kLe:
      return RowMap::Range(0, UpperBoundIntrinsic(data_, val, range));
    case FilterOp::kLt:
      return RowMap::Range(0, LowerBoundIntrinsic(data_, val, range));
    case FilterOp::kGe:
      return RowMap::Range(LowerBoundIntrinsic(data_, val, range), size_);
    case FilterOp::kGt:
      return RowMap::Range(UpperBoundIntrinsic(data_, val, range), size_);
    case FilterOp::kIsNull:
      return RowMap::Range(
          0, UpperBoundIntrinsic(data_, StringPool::Id::Null(), range));
    case FilterOp::kIsNotNull:
      return RowMap::Range(
          UpperBoundIntrinsic(data_, StringPool::Id::Null(), range), size_);
    case FilterOp::kNe:
    case FilterOp::kGlob:
      return RowMap::Range();
  }
  return RowMap::Range();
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
