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
#include "src/trace_processor/db/storage/set_id_storage.h"

#include "src/trace_processor/containers/bit_vector.h"
#include "src/trace_processor/db/storage/types.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace storage {
namespace {

using Range = RowMap::Range;

TEST(SetIdStorageUnittest, SearchEqSimple) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(3), Range(4, 10))
                    .TakeIfRange();

  ASSERT_EQ(range.size(), 2u);
  ASSERT_EQ(range.start, 4u);
  ASSERT_EQ(range.end, 6u);
}

TEST(SetIdStorageUnittest, SearchEqOnRangeBoundary) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(9), Range(6, 9))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(SetIdStorageUnittest, SearchEqOutsideRange) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(12), Range(6, 9))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(SetIdStorageUnittest, SearchEqTooBig) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kEq, SqlValue::Long(100), Range(6, 9))
                    .TakeIfRange();
  ASSERT_EQ(range.size(), 0u);
}

TEST(SetIdStorageUnittest, SearchNe) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  BitVector bv = storage.Search(FilterOp::kNe, SqlValue::Long(3), Range(1, 7))
                     .TakeIfBitVector();
  ASSERT_EQ(bv.CountSetBits(), 3u);
}

TEST(SetIdStorageUnittest, SearchLe) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kLe, SqlValue::Long(3), Range(1, 7))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 1u);
  ASSERT_EQ(range.end, 6u);
}

TEST(SetIdStorageUnittest, SearchLt) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kLt, SqlValue::Long(3), Range(1, 7))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 1u);
  ASSERT_EQ(range.end, 3u);
}

TEST(SetIdStorageUnittest, SearchGe) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kGe, SqlValue::Long(6), Range(5, 10))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 6u);
  ASSERT_EQ(range.end, 10u);
}

TEST(SetIdStorageUnittest, SearchGt) {
  std::vector storage_data{0, 0, 0, 3, 3, 3, 6, 6, 6, 9, 9, 9};

  SetIdStorage storage(storage_data.data(), 12);
  Range range = storage.Search(FilterOp::kGt, SqlValue::Long(6), Range(5, 10))
                    .TakeIfRange();
  ASSERT_EQ(range.start, 9u);
  ASSERT_EQ(range.end, 10u);
}

}  // namespace
}  // namespace storage
}  // namespace trace_processor
}  // namespace perfetto
