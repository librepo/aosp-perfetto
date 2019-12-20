/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "src/traced/probes/kallsyms/kallsyms.h"

#include <random>
#include <unordered_map>

#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

using TokenId = Kallsyms::Tokens::TokenId;

std::string Lookup(Kallsyms::Tokens& tokens, TokenId id) {
  base::StringView sv = tokens.Lookup(id);
  std::string str;
  str.reserve(sv.size() + 1);
  for (const char c : sv)
    str.push_back(c & 0x7f);
  return str;
}

TEST(KallsymsTest, Tokens) {
  Kallsyms::Tokens tokens;
  ASSERT_EQ(tokens.Add("a"), 1u);
  ASSERT_EQ(tokens.Add("bb"), 2u);
  ASSERT_EQ(tokens.Add("ccc"), 3u);
  ASSERT_EQ(tokens.Add("foobar"), 4u);
  ASSERT_EQ(tokens.Add("foobaz"), 5u);
  ASSERT_EQ(tokens.Add("_"), 6u);
  ASSERT_EQ(Lookup(tokens, 0), "");
  ASSERT_EQ(Lookup(tokens, 1), "a");
  ASSERT_EQ(Lookup(tokens, 2), "bb");
  ASSERT_EQ(Lookup(tokens, 3), "ccc");
  ASSERT_EQ(Lookup(tokens, 4), "foobar");
  ASSERT_EQ(Lookup(tokens, 5), "foobaz");
  ASSERT_EQ(Lookup(tokens, 6), "_");
  ASSERT_EQ(Lookup(tokens, 0), "");
}

TEST(KallsymsTest, ManyTokens) {
  Kallsyms::Tokens tokens;
  std::unordered_map<TokenId, std::string> tok_map;
  static std::minstd_rand rng(100);
  for (int rep = 0; rep < 10000; rep++) {
    char sym_name[128];  // Deliberately not initialized.
    size_t len = 1 + (rng() % sizeof(sym_name));
    for (size_t j = 0; j < len; j++)
      sym_name[j] = rng() & 0x7f;
    base::StringView sv(sym_name, len);
    TokenId id = tokens.Add(sv);
    ASSERT_EQ(tok_map.count(id), 0u);
    tok_map[id] = sv.ToStdString();
  }
  for (const auto& kv : tok_map) {
    ASSERT_EQ(Lookup(tokens, kv.first), kv.second);
  }
}

}  // namespace
}  // namespace perfetto
