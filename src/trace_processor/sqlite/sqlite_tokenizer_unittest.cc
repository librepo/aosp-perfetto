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

#include "src/trace_processor/sqlite/sqlite_tokenizer.h"

#include "perfetto/base/logging.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

class SqliteTokenizerTest : public ::testing::Test {};

TEST_F(SqliteTokenizerTest, EmptyString) {
  SqliteTokenizer tokenizer("");
  ASSERT_TRUE(tokenizer.Next().str.empty());
}

TEST_F(SqliteTokenizerTest, OnlySpace) {
  SqliteTokenizer tokenizer(" ");

  auto token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_SPACE);
  ASSERT_EQ(token.str, " ");

  ASSERT_TRUE(tokenizer.Next().str.empty());
}

TEST_F(SqliteTokenizerTest, SpaceColon) {
  SqliteTokenizer tokenizer(" ;");

  auto token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_SEMI);
  ASSERT_EQ(token.str, ";");

  ASSERT_TRUE(tokenizer.Next().str.empty());
}

TEST_F(SqliteTokenizerTest, Select) {
  SqliteTokenizer tokenizer("SELECT * FROM slice;");

  auto token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_GENERIC_KEYWORD);
  ASSERT_EQ(token.str, "SELECT");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_STAR);
  ASSERT_EQ(token.str, "*");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_GENERIC_KEYWORD);
  ASSERT_EQ(token.str, "FROM");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_ID);
  ASSERT_EQ(token.str, "slice");

  token = tokenizer.Next();
  ASSERT_EQ(token.token_type, SqliteTokenType::TK_SEMI);
  ASSERT_EQ(token.str, ";");

  ASSERT_TRUE(tokenizer.Next().str.empty());
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
