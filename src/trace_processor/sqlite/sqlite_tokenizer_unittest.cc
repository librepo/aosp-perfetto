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

class SqliteTokenizerTest : public ::testing::Test {
 protected:
  SqliteTokenizer tokenizer_;
};

TEST_F(SqliteTokenizerTest, EmptyString) {
  tokenizer_.Reset("");
  ASSERT_TRUE(tokenizer_.Next().str.empty());
}

TEST_F(SqliteTokenizerTest, OnlySpace) {
  tokenizer_.Reset(" ");

  auto token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_SPACE);
  ASSERT_EQ(token.str, " ");

  ASSERT_TRUE(tokenizer_.Next().str.empty());
}

TEST_F(SqliteTokenizerTest, SpaceColon) {
  tokenizer_.Reset(" ;");

  auto token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_SEMI);
  ASSERT_EQ(token.str, ";");

  ASSERT_TRUE(tokenizer_.Next().str.empty());
}

TEST_F(SqliteTokenizerTest, Select) {
  tokenizer_.Reset("SELECT * FROM slice;");

  auto token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_GENERIC_KEYWORD);
  ASSERT_EQ(token.str, "SELECT");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_STAR);
  ASSERT_EQ(token.str, "*");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_GENERIC_KEYWORD);
  ASSERT_EQ(token.str, "FROM");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_SPACE);
  ASSERT_EQ(token.str, " ");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_ID);
  ASSERT_EQ(token.str, "slice");

  token = tokenizer_.Next();
  ASSERT_EQ(token.token_type, TK_SEMI);
  ASSERT_EQ(token.str, ";");

  ASSERT_TRUE(tokenizer_.Next().str.empty());
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
