/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/db/column/range_overlay.h"

#include "src/trace_processor/db/column/fake_storage.h"
#include "src/trace_processor/db/column/utils.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace column {
namespace {

using testing::ElementsAre;
using testing::IsEmpty;

TEST(RangeOverlay, SearchAll) {
  RangeOverlay storage(FakeStorage::SearchAll(10), Range(3, 8));

  auto res = storage.Search(FilterOp::kGe, SqlValue::Long(0u), Range(1, 4));
  ASSERT_THAT(utils::ToIndexVectorForTests(res), ElementsAre(1u, 2u, 3u));
}

TEST(RangeOverlay, SearchNone) {
  RangeOverlay storage(FakeStorage::SearchNone(10), Range(3, 8));

  auto res = storage.Search(FilterOp::kGe, SqlValue::Long(0u), Range(1, 4));
  ASSERT_THAT(utils::ToIndexVectorForTests(res), IsEmpty());
}

TEST(RangeOverlay, SearchLimited) {
  RangeOverlay storage(FakeStorage::SearchSubset(10, Range(4, 5)), Range(3, 5));

  auto res = storage.Search(FilterOp::kGe, SqlValue::Long(0u), Range(1, 5));
  ASSERT_THAT(utils::ToIndexVectorForTests(res), ElementsAre(2u));
}

TEST(RangeOverlay, SearchBitVector) {
  RangeOverlay storage(
      FakeStorage::SearchSubset(8, BitVector({0, 1, 0, 1, 0, 1, 0, 0})),
      Range(3, 5));

  auto res = storage.Search(FilterOp::kGe, SqlValue::Long(0u), Range(0, 4));
  ASSERT_THAT(utils::ToIndexVectorForTests(res), ElementsAre(0, 2));
}

TEST(RangeOverlay, IndexSearch) {
  RangeOverlay storage(
      FakeStorage::SearchSubset(8, BitVector({0, 1, 0, 1, 0, 1, 0, 0})),
      Range(3, 5));

  std::vector<uint32_t> table_idx{1u, 0u, 3u};
  RangeOrBitVector res = storage.IndexSearch(
      FilterOp::kGe, SqlValue::Long(0u),
      Indices{table_idx.data(), static_cast<uint32_t>(table_idx.size()),
              Indices::State::kNonmonotonic});
  ASSERT_THAT(utils::ToIndexVectorForTests(res), ElementsAre(1u));
}

TEST(RangeOverlay, OrderedIndexSearchTrivial) {
  RangeOverlay storage(FakeStorage::SearchAll(5), Range(3, 5));

  std::vector<uint32_t> table_idx{1u, 0u, 2u};
  Range res = storage.OrderedIndexSearch(
      FilterOp::kGe, SqlValue::Long(0u),
      Indices{table_idx.data(), static_cast<uint32_t>(table_idx.size()),
              Indices::State::kNonmonotonic});
  ASSERT_EQ(res.start, 0u);
  ASSERT_EQ(res.end, 3u);
}

TEST(RangeOverlay, OrderedIndexSearchNone) {
  RangeOverlay storage(FakeStorage::SearchNone(5), Range(3, 5));

  std::vector<uint32_t> table_idx{1u, 0u, 2u};
  Range res = storage.OrderedIndexSearch(
      FilterOp::kGe, SqlValue::Long(0u),
      Indices{table_idx.data(), static_cast<uint32_t>(table_idx.size()),
              Indices::State::kNonmonotonic});
  ASSERT_EQ(res.size(), 0u);
}

}  // namespace
}  // namespace column
}  // namespace trace_processor
}  // namespace perfetto
