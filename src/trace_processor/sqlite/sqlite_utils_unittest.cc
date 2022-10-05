/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/trace_processor/sqlite/sqlite_utils.h"

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

class GetColumnsForTableTest : public ::testing::Test {
 public:
  GetColumnsForTableTest() {
    sqlite3* db = nullptr;
    PERFETTO_CHECK(sqlite3_initialize() == SQLITE_OK);
    PERFETTO_CHECK(sqlite3_open(":memory:", &db) == SQLITE_OK);
    db_.reset(db);
  }

  void PrepareValidStatement(const std::string& sql) {
    int size = static_cast<int>(sql.size());
    sqlite3_stmt* stmt;
    ASSERT_EQ(sqlite3_prepare_v2(*db_, sql.c_str(), size, &stmt, nullptr),
              SQLITE_OK);
    stmt_.reset(stmt);
  }

  void RunStatement(const std::string& sql) {
    PrepareValidStatement(sql);
    ASSERT_EQ(sqlite3_step(stmt_.get()), SQLITE_DONE);
  }

 protected:
  ScopedDb db_;
  ScopedStmt stmt_;
};

TEST_F(GetColumnsForTableTest, ValidInput) {
  RunStatement("CREATE TABLE foo (name STRING, ts INT, dur INT);");
  std::vector<SqliteTable::Column> columns;
  auto status = sqlite_utils::GetColumnsForTable(*db_, "foo", columns);
  ASSERT_TRUE(status.ok());
}

TEST_F(GetColumnsForTableTest, UnknownType) {
  // Currently GetColumnsForTable does not work with tables containing types it
  // doesn't recognise. This just ensures that the query fails rather than
  // crashing.
  RunStatement("CREATE TABLE foo (name NUM, ts INT, dur INT);");
  std::vector<SqliteTable::Column> columns;
  auto status = sqlite_utils::GetColumnsForTable(*db_, "foo", columns);
  ASSERT_FALSE(status.ok());
}

TEST(FindLineTest, InvalidOffset1) {
  std::string str = "abc\ndef\n\nghi";
  uint32_t offset = 3;

  auto error = sqlite_utils::FindLine(base::StringView(str), offset);

  ASSERT_EQ(error.line_num, 0ul);
}

TEST(FindLineTest, InvalidOffset2) {
  std::string str = "abc\ndef\n\nghi";
  uint32_t offset = 8;

  auto error = sqlite_utils::FindLine(base::StringView(str), offset);

  ASSERT_EQ(error.line_num, 0ul);
}

TEST(FindLineTest, FirstCharacter) {
  std::string str = "abc\ndef\n\nghi";
  uint32_t offset = 0;

  auto error = sqlite_utils::FindLine(base::StringView(str), offset);

  ASSERT_EQ(error.line_num, 1ul);
  ASSERT_EQ(error.offset, 0ul);
  ASSERT_EQ(error.line, "abc");
}

TEST(FindLineTest, StandardCheck) {
  std::string str = "abc\ndef\n\nghi";
  uint32_t offset = 5;

  auto error = sqlite_utils::FindLine(base::StringView(str), offset);

  ASSERT_EQ(error.line_num, 2ul);
  ASSERT_EQ(error.offset, 1ul);
  ASSERT_EQ(error.line, "def");
}

TEST(FindLineTest, TwoBreakLines) {
  std::string str = "abc\ndef\n\nghi";
  uint32_t offset = 10;

  auto error = sqlite_utils::FindLine(base::StringView(str), offset);

  ASSERT_EQ(error.line_num, 4ul);
  ASSERT_EQ(error.offset, 1ul);
  ASSERT_EQ(error.line, "ghi");
}

TEST(FindLineTest, EndsWithBreakLine) {
  std::string str = "abc\ndef\n\nghi\n";
  uint32_t offset = 10;

  auto error = sqlite_utils::FindLine(base::StringView(str), offset);

  ASSERT_EQ(error.line_num, 4ul);
  ASSERT_EQ(error.offset, 1ul);
  ASSERT_EQ(error.line, "ghi");
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
