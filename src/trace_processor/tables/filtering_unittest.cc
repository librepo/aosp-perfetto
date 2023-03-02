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

#include "src/trace_processor/tables/filtering_v2.h"
#include "src/trace_processor/tables/macros.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

#define PERFETTO_TP_TEST_TABLE_DEF(NAME, PARENT, C) \
  NAME(TestTable, "table")                          \
  PARENT(PERFETTO_TP_ROOT_TABLE_PARENT_DEF, C)      \
  C(int64_t, nums)                                  \
  C(base::Optional<int64_t>, nullable_nums)         \
  C(int64_t, sorted_nums, Column::Flag::kSorted)
PERFETTO_TP_TABLE(PERFETTO_TP_TEST_TABLE_DEF);

TestTable::~TestTable() = default;

template <typename T>
std::vector<T> RandVector(uint32_t size, T range) {
  std::vector<T> x;
  for (size_t i = 0; i < size; i++) {
    T val = static_cast<T>(rand()) % range;
    x.push_back(val);
  }
  return x;
}

class ColumnFilteringUnittests : public ::testing::Test {
 protected:
  StringPool pool_;
  TestTable table{&pool_, nullptr};
};

TEST_F(ColumnFilteringUnittests, BasicEquality) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    table.Insert(TestTable::Row(i));
  }
  RowMap row_map(0, size);
  Constraint c(table.nums().eq(5));

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 1u);
}

TEST_F(ColumnFilteringUnittests, BasicNotEqual) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    table.Insert(TestTable::Row(i));
  }
  RowMap row_map(0, size);
  Constraint c(table.nums().ne(5));

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 9u);
}

TEST_F(ColumnFilteringUnittests, BasicLessThan) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    table.Insert(TestTable::Row(i));
  }
  RowMap row_map(0, size);
  Constraint c(table.nums().lt(5));

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);

  ASSERT_EQ(row_map.size(), 5u);
}

TEST_F(ColumnFilteringUnittests, BasicLessEqual) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    table.Insert(TestTable::Row(i));
  }
  RowMap row_map(0, size);
  Constraint c(table.nums().le(5));

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 6u);
}

TEST_F(ColumnFilteringUnittests, NullableBasicEquality) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    base::Optional<int64_t> opt_val =
        (i % 2) ? base::make_optional(i) : base::nullopt;
    table.Insert(TestTable::Row(i, opt_val));
  }
  RowMap row_map(0, size);
  Constraint c(table.nullable_nums().eq(5));

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 1u);
}

TEST_F(ColumnFilteringUnittests, NullableBasicGreaterThan) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    base::Optional<int64_t> opt_val =
        (i % 2) ? base::make_optional(i) : base::nullopt;
    table.Insert(TestTable::Row(i, opt_val));
  }
  RowMap row_map(0, size);
  Constraint c(table.nullable_nums().gt(5));

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 2u);
}

TEST_F(ColumnFilteringUnittests, NullableIsNull) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    base::Optional<int64_t> opt_val =
        (i % 2) ? base::make_optional(i) : base::nullopt;
    table.Insert(TestTable::Row(i, opt_val));
  }
  RowMap row_map(0, size);
  Constraint c(table.nullable_nums().is_null());

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 5u);
}

TEST_F(ColumnFilteringUnittests, NullableIsNotNull) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    base::Optional<int64_t> opt_val =
        (i % 2) ? base::make_optional(i) : base::nullopt;
    table.Insert(TestTable::Row(i, opt_val));
  }
  RowMap row_map(0, size);
  Constraint c(table.nullable_nums().is_not_null());

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 5u);
}

TEST_F(ColumnFilteringUnittests, NonNullableIsNull) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    base::Optional<int64_t> opt_val =
        (i % 2) ? base::make_optional(i) : base::nullopt;
    table.Insert(TestTable::Row(i, opt_val));
  }
  RowMap row_map(0, size);
  Constraint c(table.nums().is_null());

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 0u);
}

TEST_F(ColumnFilteringUnittests, NonNullableIsNotNull) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    base::Optional<int64_t> opt_val =
        (i % 2) ? base::make_optional(i) : base::nullopt;
    table.Insert(TestTable::Row(i, opt_val));
  }
  RowMap row_map(0, size);
  Constraint c(table.nums().is_not_null());

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 10u);
}

TEST_F(ColumnFilteringUnittests, NonNullableSorted) {
  uint32_t size = 10;
  for (int64_t i = 0; i < size; i++) {
    base::Optional<int64_t> opt_val =
        (i % 2) ? base::make_optional(i) : base::nullopt;
    table.Insert(TestTable::Row(i, opt_val, i));
  }
  RowMap row_map(0, size);
  Constraint c(table.sorted_nums().lt(3));

  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map);
  ASSERT_EQ(row_map.size(), 3u);
}

TEST_F(ColumnFilteringUnittests, VerifyFiltering) {
  uint32_t size = 200;
  std::vector<int64_t> val_vect = RandVector<int64_t>(size, 10);
  for (size_t i = 0; i < size; i++) {
    table.Insert(TestTable::Row(val_vect[i]));
  }
  RowMap row_map_v1(0, size);
  RowMap row_map_v2(0, size);
  Constraint c(table.nums().eq(val_vect[2]));

  table.GetColumn(c.col_idx).FilterInto(c.op, c.value, &row_map_v1);
  perfetto::trace_processor::filter_v2::FilterInto(table.GetColumn(c.col_idx),
                                                   c.op, c.value, row_map_v2);
  ASSERT_NE(row_map_v2.size(), size);
  ASSERT_EQ(row_map_v1.size(), row_map_v2.size());
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
