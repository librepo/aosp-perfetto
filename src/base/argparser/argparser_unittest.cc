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

#include "src/base/argparser/argparser.h"

#include <initializer_list>
#include <string>
#include <vector>

#include "perfetto/base/logging.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

using ::testing::ElementsAreArray;

bool Parse(ArgParser& p, std::initializer_list<std::string> args) {
  // Build the argv vector as arg0\0arg1\0arg2\0.
  // We first build the string and remember the offsets, and then derive the
  // pointers to pass as argv. This is because std::string can reallocate when
  // appending, invalidating previous pointers.
  std::vector<size_t> argv_off;
  std::string argv_data;

  auto insert_arg = [&](std::string arg) {
    size_t off = argv_data.size();
    argv_off.emplace_back(off);
    argv_data.append(arg);
    argv_data.append(1, '\0');
    return off;
  };
  insert_arg("argv0");
  for (auto& arg : args)
    insert_arg(arg);

  std::vector<char*> argv;
  for (size_t off : argv_off)
    argv.emplace_back(&argv_data[off]);
  argv.emplace_back(nullptr);

  p.omit_usage_on_error_for_testing_ = true;
  return p.Parse(static_cast<int>(argv.size() - 1), argv.data());
}

struct CmdlineTestArgs {
  ArgParser p;
  Arg& a1 = p.Add("--no-arg");
  Arg& a2 = p.Add("--req").StringArgRequired();
  Arg& a3 = p.Add("--long", 'l');
  Arg& a4 = p.Add("--num", 'n').NumericArgRequired();
};

TEST(ArgparserTest, Parse) {
  {
    CmdlineTestArgs t;
    EXPECT_FALSE(Parse(t.p, {"--non-existent-opt"}));
  }
  {
    CmdlineTestArgs t;
    EXPECT_FALSE(Parse(t.p, {"-z"}));
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--no-arg"}));
    EXPECT_TRUE(t.a1.is_set());
    EXPECT_FALSE(t.a2.is_set());
    EXPECT_FALSE(t.a3.is_set());
    EXPECT_FALSE(t.a4.is_set());
  }
  {
    CmdlineTestArgs t;
    EXPECT_FALSE(Parse(t.p, {"--no-arg=argument-not-expected"}));
  }
  {
    CmdlineTestArgs t;
    EXPECT_FALSE(Parse(t.p, {"--req"}));
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--req=foo-bar baz"}));
    EXPECT_FALSE(t.a1.is_set());
    EXPECT_TRUE(t.a2.is_set());
    EXPECT_EQ(t.a2.value(), "foo-bar baz");
    EXPECT_FALSE(t.a3.is_set());
    EXPECT_FALSE(t.a4.is_set());
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--req", "foo-bar baz"}));
    EXPECT_FALSE(t.a1.is_set());
    EXPECT_TRUE(t.a2.is_set());
    EXPECT_EQ(t.a2.value(), "foo-bar baz");
    EXPECT_FALSE(t.a3.is_set());
    EXPECT_FALSE(t.a4.is_set());
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--long"}));
    EXPECT_FALSE(t.a1.is_set());
    EXPECT_FALSE(t.a2.is_set());
    EXPECT_TRUE(t.a3.is_set());
    EXPECT_FALSE(t.a4.is_set());
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"-l"}));
    EXPECT_FALSE(t.a1.is_set());
    EXPECT_FALSE(t.a2.is_set());
    EXPECT_TRUE(t.a3.is_set());
    EXPECT_FALSE(t.a4.is_set());
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"-n", "42"}));
    EXPECT_FALSE(t.a1.is_set());
    EXPECT_FALSE(t.a2.is_set());
    EXPECT_FALSE(t.a3.is_set());
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_val(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"-n42"}));
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_val(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--num=42"}));
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_val(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--num", "42"}));
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_val(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"-ln42"}));
    EXPECT_TRUE(t.a3.is_set());
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_val(), 42);
  }
}

TEST(ArgparserTest, Dependencies) {
  {
    ArgParser p;
    auto& arg1 = p.Add("--flush");
    p.Add("--flush-timeout").Requires(arg1).NumericArgRequired();

    EXPECT_TRUE(Parse(p, {"--flush"}));
    EXPECT_TRUE(Parse(p, {"--flush", "--flush-timeout=10"}));
    EXPECT_FALSE(Parse(p, {"--flush-timeout=10"}));
  }
  {
    ArgParser p;
    auto& arg1 = p.Add("--a");
    auto& arg2 = p.Add("--b").Requires(arg1);
    p.Add("--c").Requires(arg2);

    ASSERT_TRUE(Parse(p, {"--a"}));

    EXPECT_FALSE(Parse(p, {"--b"}));
    EXPECT_FALSE(Parse(p, {"--c"}));
    EXPECT_FALSE(Parse(p, {"--b", "--c"}));
    EXPECT_FALSE(Parse(p, {"--a", "--c"}));
    EXPECT_TRUE(Parse(p, {"--a"}));
    EXPECT_TRUE(Parse(p, {"--a", "--b"}));
    EXPECT_TRUE(Parse(p, {"--a", "--b", "--c"}));
  }
}

TEST(ArgparserTest, MutuallyExclusive) {
  {
    ArgParser p;
    auto& arg1 = p.Add("--print-foo");
    auto& arg2 = p.Add("--print-bar");
    auto& arg3 = p.Add("--scan-foo");
    auto& arg4 = p.Add("--scan-bar");
    auto& arg5 = p.Add("--scan-baz");
    p.MutuallyExclusive({&arg1, &arg2});
    p.MutuallyExclusive({&arg3, &arg4, &arg5});

    EXPECT_TRUE(Parse(p, {"--print-foo"}));
    EXPECT_TRUE(Parse(p, {"--print-bar"}));
    EXPECT_FALSE(Parse(p, {"--print-foo", "--print-bar"}));
    EXPECT_TRUE(Parse(p, {"--print-foo", "--scan-foo"}));
    EXPECT_TRUE(Parse(p, {"--print-foo", "--scan-bar"}));
    EXPECT_FALSE(Parse(p, {"--print-foo", "--scan-bar", "--scan-baz"}));
    EXPECT_FALSE(Parse(p, {"--scan-foo", "--scan-bar"}));
    EXPECT_TRUE(Parse(p, {"--scan-foo", "--print-bar"}));
  }
}

TEST(ArgparserTest, MutuallyExclusiveGroups) {
  {
    ArgParser p;
    ArgGroup& g1 = p.AddGroup("record options");
    ArgGroup& g2 = p.AddGroup("query options");

    p.Add("--time").Group(g1);
    p.Add("--buffer").Group(g1);
    p.Add("--size").Group(g1);

    auto& query = p.Add("--query").Group(g2);
    auto& query_raw = p.Add("--query-raw").Group(g2);
    p.MutuallyExclusive({&query, &query_raw});

    p.MutuallyExclusive({&g1, &g2});

    EXPECT_TRUE(Parse(p, {"--time", "--buffer"}));
    EXPECT_TRUE(Parse(p, {"--query"}));
    EXPECT_TRUE(Parse(p, {"--query-raw"}));
    EXPECT_FALSE(Parse(p, {"--query", "--query-raw"}));
    EXPECT_FALSE(Parse(p, {"--query", "--time"}));
    EXPECT_FALSE(Parse(p, {"--time", "--query"}));
    EXPECT_FALSE(Parse(p, {"--time", "--query", "--buffer"}));
    EXPECT_FALSE(Parse(p, {"--size", "--query-raw"}));
  }
}

TEST(ArgparserTest, PositionalArgs) {
  {
    ArgParser p;
    p.Add("--foo").StringArgRequired();
    p.Add("--bar");
    EXPECT_TRUE(Parse(p, {"--foo", "foo value", "--bar", "--", "positional"}));
    EXPECT_THAT(p.positional_args(), ElementsAreArray({"positional"}));
  }
  {
    ArgParser p;
    p.Add("--foo").StringArgRequired();
    p.Add("--bar").StringArgRequired();
    EXPECT_TRUE(Parse(p, {"--foo=1", "--bar=2", "--"}));
    EXPECT_TRUE(p.positional_args().empty());
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    EXPECT_TRUE(Parse(p, {"--foo", "foo value", "one", "two 2", "three"}));
    EXPECT_EQ(foo.value(), "foo value");
    ASSERT_EQ(p.positional_args().size(), 3u);
    EXPECT_THAT(p.positional_args(),
                ElementsAreArray({"one", "two 2", "three"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    EXPECT_TRUE(Parse(p, {"one", "--foo", "foo value", "two 2", "three"}));
    EXPECT_EQ(foo.value(), "foo value");
    EXPECT_THAT(p.positional_args(),
                ElementsAreArray({"one", "two 2", "three"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    EXPECT_TRUE(Parse(p, {"--foo", "foo value", "--", "one"}));
    EXPECT_EQ(foo.value(), "foo value");
    EXPECT_THAT(p.positional_args(), ElementsAreArray({"one"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    EXPECT_TRUE(Parse(p, {"one", "two", "three"}));
    EXPECT_FALSE(foo.is_set());
    EXPECT_THAT(p.positional_args(), ElementsAreArray({"one", "two", "three"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    EXPECT_TRUE(Parse(p, {"--", "one", "two", "three"}));
    EXPECT_FALSE(foo.is_set());
    EXPECT_THAT(p.positional_args(), ElementsAreArray({"one", "two", "three"}));
  }
}

TEST(ArgparserTest, MutuallyExclusiveMixed) {
  {
    ArgParser p;
    ArgGroup& g1 = p.AddGroup("record options");
    ArgGroup& g2 = p.AddGroup("query options");

    p.Add("--time").Group(g1);
    p.Add("--buffer").Group(g1);
    p.Add("--size").Group(g1);

    auto& query = p.Add("--query").Group(g2);
    auto& query_raw = p.Add("--query-raw").Group(g2);
    p.MutuallyExclusive({&query, &query_raw});

    auto& version = p.Add("--version");
    p.MutuallyExclusive({&g1, &g2, &version});

    EXPECT_TRUE(Parse(p, {"--version"}));
    EXPECT_TRUE(Parse(p, {"--time", "--buffer"}));
    EXPECT_FALSE(Parse(p, {"--time", "--version"}));
    EXPECT_FALSE(Parse(p, {"--version", "--query-raw"}));
    EXPECT_FALSE(Parse(p, {"--buffer", "--query"}));
  }
}

TEST(ArgparserTest, HelpText) {
  ArgParser p;
  auto& help_group_1 = p.AddHelpSection("General options");
  auto& help_group_2 = p.AddHelpSection("Rare options");

  p.Add("--gen-one", 'a').HelpGroup(help_group_1).Help("General option 1");

  p.Add("--gen-two", 'b').HelpGroup(help_group_1).Help("General option 2");

  p.Add("--top-1", '1')
      .Help(
          "This is a long description of an option that goes on the top "
          "without any group");

  p.Add("--rare-1")
      .HelpGroup(help_group_2)
      .Help(
          "This is a loooooooooooooooooooooooooooooooooooooooooooooooooooong "
          "description of the command");
  p.Add("--rare-2")
      .HelpGroup(help_group_2)
      .Help(
          "This is another "
          "loooooooooooooooooooooooooooooooooooooooooooooooooooong "
          "description with a "
          "loooooooooooooooooooooooooooooooooooooooooooooooooooong cmdline");

  EXPECT_EQ(p.GenHelpMsg(), R"(Usage:
  --help -h                  : Show this message
  --top-1 -1                 : This is a long description of an option that
                               goes on the top without any group

General options:
  --gen-one -a               : General option 1
  --gen-two -b               : General option 2

Rare options:
  --rare-1                   : This is a
                               loooooooooooooooooooooooooooooooooooooooooooooooooooong
                               description of the command
  --rare-2                   : This is another
                               loooooooooooooooooooooooooooooooooooooooooooooooooooong
                               description with a
                               loooooooooooooooooooooooooooooooooooooooooooooooooooong
                               cmdline
)");
}

}  // namespace
}  // namespace base
}  // namespace perfetto
