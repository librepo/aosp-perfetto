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
#include "src/trace_processor/db/storage/id_storage.h"
#include <limits>

#include "perfetto/trace_processor/basic_types.h"
#include "src/trace_processor/db/storage/types.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {

inline bool operator==(const RowMap::Range& a, const RowMap::Range& b) {
  return std::tie(a.start, a.end) == std::tie(b.start, b.end);
}

inline bool operator==(const BitVector& a, const BitVector& b) {
  return a.size() == b.size() && a.CountSetBits() == b.CountSetBits();
}

inline bool operator==(const RangeOrBitVector& a, const RangeOrBitVector& b) {
  if (a.IsBitVector()) {
    if (!b.IsBitVector()) {
      return false;
    }
    return std::get_if<BitVector>(&a.val) == std::get_if<BitVector>(&a.val);
  }
  // a is range
  if (b.IsBitVector()) {
    return false;
  }
  return std::get_if<RowMap::Range>(&a.val) ==
         std::get_if<RowMap::Range>(&a.val);
}

namespace storage {
namespace {

using Range = RowMap::Range;

TEST(IdStorageUnittest, InvalidSearchConstraints) {
  IdStorage storage(100);
  Range test_range(10, 20);
  Range full_range(0, 20);
  Range empty_range;

  // NULL checks
  SqlValue val;
  val.type = SqlValue::kNull;
  Range search_result =
      storage.Search(FilterOp::kIsNull, val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, empty_range);
  search_result =
      storage.Search(FilterOp::kIsNotNull, val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, full_range);

  // FilterOp checks
  search_result =
      storage.Search(FilterOp::kGlob, SqlValue::Long(15), test_range)
          .TakeIfRange();
  ASSERT_EQ(search_result, empty_range);
  search_result =
      storage.Search(FilterOp::kRegex, SqlValue::Long(15), test_range)
          .TakeIfRange();
  ASSERT_EQ(search_result, empty_range);

  // Type checks
  search_result =
      storage.Search(FilterOp::kGe, SqlValue::String("cheese"), test_range)
          .TakeIfRange();
  ASSERT_EQ(search_result, empty_range);

  // Value bounds
  SqlValue max_val = SqlValue::Long(
      static_cast<int64_t>(std::numeric_limits<uint32_t>::max()) + 10);
  search_result =
      storage.Search(FilterOp::kGe, max_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, empty_range);
  search_result =
      storage.Search(FilterOp::kGt, max_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, empty_range);
  search_result =
      storage.Search(FilterOp::kEq, max_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, empty_range);

  search_result =
      storage.Search(FilterOp::kLe, max_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, full_range);
  search_result =
      storage.Search(FilterOp::kLt, max_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, full_range);
  search_result =
      storage.Search(FilterOp::kNe, max_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, full_range);

  SqlValue min_val = SqlValue::Long(
      static_cast<int64_t>(std::numeric_limits<uint32_t>::min()) - 1);
  search_result =
      storage.Search(FilterOp::kGe, min_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, full_range);
  search_result =
      storage.Search(FilterOp::kGt, min_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, full_range);
  search_result =
      storage.Search(FilterOp::kNe, min_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, full_range);

  search_result =
      storage.Search(FilterOp::kLe, min_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, empty_range);
  search_result =
      storage.Search(FilterOp::kLt, min_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, empty_range);
  search_result =
      storage.Search(FilterOp::kEq, min_val, test_range).TakeIfRange();
  ASSERT_EQ(search_result, empty_range);
}

TEST(IdStorageUnittest, SearchEqSimple) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(15), Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 1u);
  ASSERT_EQ(range.start, 15u);
  ASSERT_EQ(range.end, 16u);
}

TEST(IdStorageUnittest, SearchEqOnRangeBoundary) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(20), Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(IdStorageUnittest, SearchEqOutsideRange) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(25), Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(IdStorageUnittest, SearchEqTooBig) {
  IdStorage storage(100);
  Range range =
      storage.Search(FilterOp::kEq, SqlValue::Long(125), Range(10, 20))
          .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(IdStorageUnittest, SearchLtNumericMax) {
  IdStorage storage(100);
  Range range = storage
                    .Search(FilterOp::kLt,
                            SqlValue::Long(std::numeric_limits<int64_t>::max()),
                            Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 20u);
}

TEST(IdStorageUnittest, SearchGtNumericMin) {
  IdStorage storage(100);
  Range range = storage
                    .Search(FilterOp::kGt,
                            SqlValue::Long(std::numeric_limits<int64_t>::min()),
                            Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 20u);
}

TEST(IdStorageUnittest, SearchLe) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kLe, SqlValue::Long(50), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 30u);
  ASSERT_EQ(range.end, 51u);
}

TEST(IdStorageUnittest, SearchLt) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kLt, SqlValue::Long(50), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 30u);
  ASSERT_EQ(range.end, 50u);
}

TEST(IdStorageUnittest, SearchGe) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kGe, SqlValue::Long(40), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 40u);
  ASSERT_EQ(range.end, 70u);
}

TEST(IdStorageUnittest, SearchGt) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kGt, SqlValue::Long(40), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 41u);
  ASSERT_EQ(range.end, 70u);
}

TEST(IdStorageUnittest, SearchNe) {
  IdStorage storage(100);
  BitVector bv =
      storage.Search(FilterOp::kNe, SqlValue::Long(40), Range(30, 70))
          .TakeIfBitVector();
  ASSERT_EQ(bv.CountSetBits(), 39u);
}

TEST(IdStorageUnittest, SearchNeInvalidNum) {
  IdStorage storage(100);
  Range r = storage.Search(FilterOp::kNe, SqlValue::Long(-1), Range(30, 70))
                .TakeIfRange();
  ASSERT_EQ(r.size(), 70u);
}

TEST(IdStorageUnittest, IndexSearchEqSimple) {
  IdStorage storage(12);
  std::vector<uint32_t> indices{1, 3, 5, 7, 9, 11, 2, 4};

  BitVector bv =
      storage
          .IndexSearch(FilterOp::kEq, SqlValue::Long(3), indices.data(),
                       static_cast<uint32_t>(indices.size()), false)
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 1u);
  ASSERT_TRUE(bv.IsSet(1));
}

TEST(IdStorageUnittest, IndexSearchEqTooBig) {
  IdStorage storage(12);
  std::vector<uint32_t> indices{1, 3, 5, 7, 9, 11, 2, 4};

  BitVector bv =
      storage
          .IndexSearch(FilterOp::kEq, SqlValue::Long(20), indices.data(),
                       static_cast<uint32_t>(indices.size()), false)
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 0u);
}

TEST(IdStorageUnittest, IndexSearchNe) {
  IdStorage storage(12);
  std::vector<uint32_t> indices{1, 3, 5, 7, 9, 11, 2, 4};

  BitVector bv =
      storage
          .IndexSearch(FilterOp::kNe, SqlValue::Long(3), indices.data(),
                       static_cast<uint32_t>(indices.size()), false)
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 7u);
  ASSERT_FALSE(bv.IsSet(1));
}

TEST(IdStorageUnittest, IndexSearchLe) {
  IdStorage storage(12);
  std::vector<uint32_t> indices{1, 3, 5, 7, 9, 11, 2, 4};

  BitVector bv =
      storage
          .IndexSearch(FilterOp::kLe, SqlValue::Long(3), indices.data(),
                       static_cast<uint32_t>(indices.size()), false)
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 3u);
  ASSERT_TRUE(bv.IsSet(0));
  ASSERT_TRUE(bv.IsSet(1));
  ASSERT_TRUE(bv.IsSet(6));
}

TEST(IdStorageUnittest, IndexSearchLt) {
  IdStorage storage(12);
  std::vector<uint32_t> indices{1, 3, 5, 7, 9, 11, 2, 4};

  BitVector bv =
      storage
          .IndexSearch(FilterOp::kLt, SqlValue::Long(3), indices.data(),
                       static_cast<uint32_t>(indices.size()), false)
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 2u);
}

TEST(IdStorageUnittest, IndexSearchGe) {
  IdStorage storage(12);
  std::vector<uint32_t> indices{1, 3, 5, 7, 9, 11, 2, 4};

  BitVector bv =
      storage
          .IndexSearch(FilterOp::kGe, SqlValue::Long(6), indices.data(),
                       static_cast<uint32_t>(indices.size()), false)
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 3u);
}

TEST(IdStorageUnittest, IndexSearchGt) {
  IdStorage storage(12);
  std::vector<uint32_t> indices{1, 3, 5, 7, 9, 11, 2, 4};

  BitVector bv =
      storage
          .IndexSearch(FilterOp::kGt, SqlValue::Long(6), indices.data(),
                       static_cast<uint32_t>(indices.size()), false)
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 3u);
  ASSERT_TRUE(bv.IsSet(3));
  ASSERT_TRUE(bv.IsSet(4));
  ASSERT_TRUE(bv.IsSet(5));
}

TEST(IdStorageUnittest, SearchWithIdAsDoubleSimple) {
  IdStorage storage(100);
  SqlValue double_val = SqlValue::Double(15.0);
  SqlValue long_val = SqlValue::Long(15);

  ASSERT_EQ(storage.Search(FilterOp::kEq, double_val, Range(10, 20)),
            storage.Search(FilterOp::kEq, long_val, Range(10, 20)));
  ASSERT_EQ(storage.Search(FilterOp::kNe, double_val, Range(10, 20)),
            storage.Search(FilterOp::kNe, long_val, Range(10, 20)));
  ASSERT_EQ(storage.Search(FilterOp::kLe, double_val, Range(10, 20)),
            storage.Search(FilterOp::kLe, long_val, Range(10, 20)));
  ASSERT_EQ(storage.Search(FilterOp::kLt, double_val, Range(10, 20)),
            storage.Search(FilterOp::kLt, long_val, Range(10, 20)));
  ASSERT_EQ(storage.Search(FilterOp::kGe, double_val, Range(10, 20)),
            storage.Search(FilterOp::kGe, long_val, Range(10, 20)));
  ASSERT_EQ(storage.Search(FilterOp::kGt, double_val, Range(10, 20)),
            storage.Search(FilterOp::kGt, long_val, Range(10, 20)));
}

TEST(IdStorageUnittest, SearchWithIdAsDouble) {
  IdStorage storage(100);

  Range res =
      storage.Search(FilterOp::kEq, SqlValue::Double(15.5), Range(10, 20))
          .TakeIfRange();
  ASSERT_EQ(res, Range());

  res = storage.Search(FilterOp::kNe, SqlValue::Double(15.5), Range(10, 20))
            .TakeIfRange();
  ASSERT_EQ(res, Range(0, 20));

  res = storage.Search(FilterOp::kLe, SqlValue::Double(15.5), Range(10, 20))
            .TakeIfRange();
  ASSERT_EQ(res, Range(10, 16));

  res = storage.Search(FilterOp::kLt, SqlValue::Double(15.5), Range(10, 20))
            .TakeIfRange();
  ASSERT_EQ(res, Range(10, 16));

  res = storage.Search(FilterOp::kGe, SqlValue::Double(15.5), Range(10, 20))
            .TakeIfRange();
  ASSERT_EQ(res, Range(16, 20));

  res = storage.Search(FilterOp::kGt, SqlValue::Double(15.5), Range(10, 20))
            .TakeIfRange();
  ASSERT_EQ(res, Range(16, 20));
}

TEST(IdStorageUnittest, Sort) {
  std::vector<uint32_t> order{4, 3, 6, 1, 5};
  IdStorage storage(10);
  storage.Sort(order.data(), 5);

  std::vector<uint32_t> sorted_order{1, 3, 4, 5, 6};
  ASSERT_EQ(order, sorted_order);
}

}  // namespace
}  // namespace storage
}  // namespace trace_processor
}  // namespace perfetto
