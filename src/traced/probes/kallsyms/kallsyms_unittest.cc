/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/temp_file.h"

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
    static const size_t kNameMax = 128;
    std::string sym_name;
    sym_name.reserve(kNameMax);
    size_t len = 1 + (rng() % kNameMax);
    for (size_t j = 0; j < len; j++)
      sym_name.push_back(rng() & 0x7f);
    TokenId id = tokens.Add(sym_name);
    ASSERT_EQ(tok_map.count(id), 0u);
    tok_map[id] = sym_name;
  }
  for (const auto& kv : tok_map) {
    ASSERT_EQ(Lookup(tokens, kv.first), kv.second);
  }
}

TEST(KallsymsTest, TrickyCases) {
  base::TempFile tmp = base::TempFile::Create();
  static const char kContents[] = R"(
ffffff8f73e2fa00 t one
ffffff8f73e2fa02 t two_
ffffff8f73e2fa04 t _three  [module_name_ignored]
ffffff8f73e2fa04 x ignore
ffffff8f73e2fa06 t _fo_ur_
ffffff8f73e2fa08 t ignore.cfi
ffffff8f73e2fa08 t _five__
ffffff8f73e2fa0a t __si__x__
)";
  base::WriteAll(tmp.fd(), kContents, sizeof(kContents));
  base::FlushFile(tmp.fd());

  Kallsyms kallsyms;
  kallsyms.Parse(tmp.path().c_str());
  ASSERT_EQ(kallsyms.num_syms(), 6u);
  EXPECT_EQ(kallsyms.Lookup(0xffffff8f73e2fa00ULL), "one");
  EXPECT_EQ(kallsyms.Lookup(0xffffff8f73e2fa02ULL), "two_");
  EXPECT_EQ(kallsyms.Lookup(0xffffff8f73e2fa04ULL), "_three");
  EXPECT_EQ(kallsyms.Lookup(0xffffff8f73e2fa06ULL), "_fo_ur_");
  EXPECT_EQ(kallsyms.Lookup(0xffffff8f73e2fa08ULL), "_five__");
  EXPECT_EQ(kallsyms.Lookup(0xffffff8f73e2fa0aULL), "__si__x__");
}

}  // namespace
}  // namespace perfetto
