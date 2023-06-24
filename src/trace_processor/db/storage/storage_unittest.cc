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
#include "src/trace_processor/db/storage/numeric_storage.h"
#include "src/trace_processor/db/storage/string_storage.h"

#include "src/trace_processor/db/storage/types.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace storage {
namespace {

using Range = RowMap::Range;

TEST(NumericStorageUnittest, StableSortTrivial) {
  std::vector<uint32_t> data_vec{0, 1, 2, 0, 1, 2, 0, 1, 2};
  std::vector<uint32_t> out = {0, 1, 2, 3, 4, 5, 6, 7, 8};

  NumericStorage storage(data_vec.data(), 9, ColumnType::kUint32);
  RowMap rm(0, 9);
  storage.StableSort(out.data(), 9);

  std::vector<uint32_t> stable_out{0, 3, 6, 1, 4, 7, 2, 5, 8};
  ASSERT_EQ(out, stable_out);
}

TEST(NumericStorageUnittest, StableSort) {
  std::vector<uint32_t> data_vec{0, 1, 2, 0, 1, 2, 0, 1, 2};
  std::vector<uint32_t> out = {1, 7, 4, 0, 6, 3, 2, 5, 8};

  NumericStorage storage(data_vec.data(), 9, ColumnType::kUint32);
  RowMap rm(0, 9);
  storage.StableSort(out.data(), 9);

  std::vector<uint32_t> stable_out{0, 6, 3, 1, 7, 4, 2, 5, 8};
  ASSERT_EQ(out, stable_out);
}

TEST(NumericStorageUnittest, CompareFast) {
  std::vector<uint32_t> data_vec(128);
  std::iota(data_vec.begin(), data_vec.end(), 0);
  NumericStorage storage(data_vec.data(), 128, ColumnType::kUint32);
  RangeOrBitVector range_or_bv =
      storage.Search(FilterOp::kGe, SqlValue::Long(100), Range(0, 128));
  BitVector bv = range_or_bv.TakeIfBitVector();
  ASSERT_TRUE(range_or_bv.IsBitVector());
  ASSERT_EQ(bv.CountSetBits(), 28u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 100u);
}

TEST(NumericStorageUnittest, CompareSorted) {
  std::vector<uint32_t> data_vec(128);
  std::iota(data_vec.begin(), data_vec.end(), 0);
  NumericStorage storage(data_vec.data(), 128, ColumnType::kUint32, true);
  Range range =
      storage.Search(FilterOp::kGe, SqlValue::Long(100), Range(0, 128))
          .TakeIfRange();
  ASSERT_EQ(range.size(), 28u);
  ASSERT_EQ(range.start, 100u);
  ASSERT_EQ(range.end, 128u);
}

TEST(NumericStorageUnittest, CompareSortedIndexesGreaterEqual) {
  std::vector<uint32_t> data_vec{30, 40, 50, 60, 90, 80, 70, 0, 10, 20};
  std::vector<uint32_t> sorted_order{7, 8, 9, 0, 1, 2, 3, 6, 5, 4};

  NumericStorage storage(data_vec.data(), 10, ColumnType::kUint32);

  Range range = storage
                    .IndexSearch(FilterOp::kGe, SqlValue::Long(60),
                                 sorted_order.data(), 10, true)
                    .TakeIfRange();

  ASSERT_EQ(range.size(), 4u);
  ASSERT_EQ(range.start, 6u);
  ASSERT_EQ(range.end, 10u);
}

TEST(NumericStorageUnittest, CompareSortedIndexesLess) {
  std::vector<uint32_t> data_vec{30, 40, 50, 60, 90, 80, 70, 0, 10, 20};
  std::vector<uint32_t> sorted_order{7, 8, 9, 0, 1, 2, 3, 6, 5, 4};

  NumericStorage storage(data_vec.data(), 10, ColumnType::kUint32);

  Range range = storage
                    .IndexSearch(FilterOp::kLt, SqlValue::Long(60),
                                 sorted_order.data(), 10, true)
                    .TakeIfRange();

  ASSERT_EQ(range.size(), 6u);
  ASSERT_EQ(range.start, 0u);
  ASSERT_EQ(range.end, 6u);
}

TEST(NumericStorageUnittest, CompareSortedIndexesEqual) {
  std::vector<uint32_t> data_vec{30, 40, 50, 60, 90, 80, 70, 0, 10, 20};
  std::vector<uint32_t> sorted_order{7, 8, 9, 0, 1, 2, 3, 6, 5, 4};

  NumericStorage storage(data_vec.data(), 10, ColumnType::kUint32);

  Range range = storage
                    .IndexSearch(FilterOp::kEq, SqlValue::Long(60),
                                 sorted_order.data(), 10, true)
                    .TakeIfRange();

  ASSERT_EQ(range.size(), 1u);
  ASSERT_EQ(range.start, 6u);
  ASSERT_EQ(range.end, 7u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicEqSimple) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(15), Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 1u);
  ASSERT_EQ(range.start, 15u);
  ASSERT_EQ(range.end, 16u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicEqOnRangeBoundary) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(20), Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicEqOutsideRange) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(25), Range(10, 20))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicEqTooBig) {
  IdStorage storage(100);
  Range range =
      storage.Search(FilterOp::kEq, SqlValue::Long(125), Range(10, 20))
          .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicLe) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kLe, SqlValue::Long(50), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 30u);
  ASSERT_EQ(range.end, 51u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicLt) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kLt, SqlValue::Long(50), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 30u);
  ASSERT_EQ(range.end, 50u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicGe) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kGe, SqlValue::Long(40), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 40u);
  ASSERT_EQ(range.end, 70u);
}

TEST(IdStorageUnittest, BinarySearchIntrinsicGt) {
  IdStorage storage(100);
  Range range = storage.Search(FilterOp::kGt, SqlValue::Long(40), Range(30, 70))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 41u);
  ASSERT_EQ(range.end, 70u);
}

TEST(IdStorageUnittest, Sort) {
  std::vector<uint32_t> order{4, 3, 6, 1, 5};
  IdStorage storage(10);
  storage.Sort(order.data(), 5);

  std::vector<uint32_t> sorted_order{1, 3, 4, 5, 6};
  ASSERT_EQ(order, sorted_order);
}

TEST(StringStorageUnittest, LinearSearchEq) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage.Search(FilterOp::kEq, SqlValue::String("pizza"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 1u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 2u);
}

TEST(StringStorageUnittest, LinearSearchNe) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage.Search(FilterOp::kNe, SqlValue::String("pizza"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 5u);
}

TEST(StringStorageUnittest, LinearSearchLe) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage.Search(FilterOp::kLe, SqlValue::String("noodles"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 2u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 0u);
  ASSERT_EQ(bv.IndexOfNthSet(1), 5u);
}

TEST(StringStorageUnittest, LinearSearchLt) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage.Search(FilterOp::kLt, SqlValue::String("pasta"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 3u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 0u);
  ASSERT_EQ(bv.IndexOfNthSet(1), 4u);
  ASSERT_EQ(bv.IndexOfNthSet(2), 5u);
}

TEST(StringStorageUnittest, LinearSearchGe) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage.Search(FilterOp::kGe, SqlValue::String("noodles"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 4u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 1u);
  ASSERT_EQ(bv.IndexOfNthSet(1), 2u);
  ASSERT_EQ(bv.IndexOfNthSet(2), 3u);
  ASSERT_EQ(bv.IndexOfNthSet(3), 4u);
}

TEST(StringStorageUnittest, LinearSearchGt) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage.Search(FilterOp::kGt, SqlValue::String("pasta"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 2u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 2u);
  ASSERT_EQ(bv.IndexOfNthSet(1), 3u);
}

TEST(StringStorageUnittest, LinearSearchIsNull) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }
  ids.insert(ids.begin() + 3, StringPool::Id::Null());

  StringStorage storage(&pool, ids.data(), 7);
  BitVector bv =
      storage.Search(FilterOp::kIsNull, SqlValue::String("pasta"), Range(0, 7))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 1u);
}

TEST(StringStorageUnittest, LinearSearchIsNotNull) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }
  ids.insert(ids.begin() + 3, StringPool::Id::Null());

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage
          .Search(FilterOp::kIsNotNull, SqlValue::String("pasta"), Range(0, 7))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 6u);
}

TEST(StringStorageUnittest, LinearSearchGlob) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }
  ids.insert(ids.begin() + 3, StringPool::Id::Null());

  StringStorage storage(&pool, ids.data(), 6);
  BitVector bv =
      storage.Search(FilterOp::kGlob, SqlValue::String("p*"), Range(0, 7))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 3u);
}

TEST(StringStorageUnittest, BinarySearchEq) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6, true);
  RangeOrBitVector ret =
      storage.Search(FilterOp::kEq, SqlValue::String("ccc"), Range(0, 6));

  ASSERT_TRUE(ret.IsRange());

  Range range = ret.TakeIfRange();
  ASSERT_EQ(range.size(), 1u);
  ASSERT_EQ(range.start, 2u);
}

TEST(StringStorageUnittest, BinarySearchNe) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6, true);
  BitVector bv =
      storage.Search(FilterOp::kNe, SqlValue::String("ccc"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 5u);
}

TEST(StringStorageUnittest, BinarySearchLe) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6, true);
  RangeOrBitVector ret =
      storage.Search(FilterOp::kLe, SqlValue::String("ccc"), Range(0, 6));

  ASSERT_TRUE(ret.IsRange());

  Range range = ret.TakeIfRange();
  ASSERT_EQ(range.size(), 3u);
  ASSERT_EQ(range.start, 0u);
}

TEST(StringStorageUnittest, BinarySearchLt) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6, true);
  RangeOrBitVector ret =
      storage.Search(FilterOp::kLt, SqlValue::String("ccc"), Range(0, 6));

  ASSERT_TRUE(ret.IsRange());

  Range range = ret.TakeIfRange();
  ASSERT_EQ(range.size(), 2u);
  ASSERT_EQ(range.start, 0u);
}

TEST(StringStorageUnittest, BinarySearchGe) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6, true);
  RangeOrBitVector ret =
      storage.Search(FilterOp::kGe, SqlValue::String("ccc"), Range(0, 6));

  ASSERT_TRUE(ret.IsRange());

  Range range = ret.TakeIfRange();
  ASSERT_EQ(range.size(), 4u);
  ASSERT_EQ(range.start, 2u);
}

TEST(StringStorageUnittest, BinarySearchGt) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6, true);
  RangeOrBitVector ret =
      storage.Search(FilterOp::kGt, SqlValue::String("ccc"), Range(0, 6));

  ASSERT_TRUE(ret.IsRange());

  Range range = ret.TakeIfRange();
  ASSERT_EQ(range.size(), 3u);
  ASSERT_EQ(range.start, 3u);
}

TEST(StringStorageUnittest, BinarySearchIsNull) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }
  ids.insert(ids.begin(), {StringPool::Id::Null(), StringPool::Id::Null(),
                           StringPool::Id::Null()});

  StringStorage storage(&pool, ids.data(), 9);
  BitVector bv =
      storage.Search(FilterOp::kIsNull, SqlValue::String("pasta"), Range(0, 9))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 3u);
}

TEST(StringStorageUnittest, BinarySearchIsNotNull) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }
  ids.insert(ids.begin(), {StringPool::Id::Null(), StringPool::Id::Null(),
                           StringPool::Id::Null()});

  StringStorage storage(&pool, ids.data(), 9);
  BitVector bv =
      storage
          .Search(FilterOp::kIsNotNull, SqlValue::String("pasta"), Range(0, 9))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 6u);
}

TEST(StringStorageUnittest, BinarySearchGlob) {
  std::vector<std::string> strings{"aaa", "bbb", "ccc", "ddd", "eee", "fff"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }

  StringStorage storage(&pool, ids.data(), 6, true);
  BitVector bv =
      storage.Search(FilterOp::kGlob, SqlValue::String("ccc"), Range(0, 6))
          .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 1u);
}

TEST(StringStorageUnittest, IndexSearchEq) {
  std::vector<std::string> strings{"cheese",  "pasta", "pizza",
                                   "pierogi", "onion", "fries"};
  std::vector<StringPool::Id> ids;
  StringPool pool;
  for (const auto& string : strings) {
    ids.push_back(pool.InternString(base::StringView(string)));
  }
  ids.insert(ids.begin() + 3, StringPool::Id::Null());

  StringStorage storage(&pool, ids.data(), 7);
  std::vector<uint32_t> indices{6, 5, 4, 3, 2, 1, 0};
  BitVector bv = storage
                     .IndexSearch(FilterOp::kEq, SqlValue::String("pasta"),
                                  indices.data(), 7)
                     .TakeIfBitVector();

  ASSERT_EQ(bv.CountSetBits(), 1u);
  ASSERT_EQ(bv.IndexOfNthSet(0), 5u);
}

}  // namespace
}  // namespace storage
}  // namespace trace_processor
}  // namespace perfetto
