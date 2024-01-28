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
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/temp_file.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

using ::testing::ElementsAreArray;

bool Parse(ArgParser& p,
           std::initializer_list<std::string> args,
           bool suppress_help = true) {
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

  p.SuppressHelpForTesting(suppress_help);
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
    // unrecognized option `--non-existent-opt'.
    EXPECT_FALSE(Parse(t.p, {"--non-existent-opt"}));
  }
  {
    CmdlineTestArgs t;
    // invalid option -- z.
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
    // option `--no-arg' doesn't allow an argument.
    EXPECT_FALSE(Parse(t.p, {"--no-arg=argument-not-expected"}));
  }
  {
    CmdlineTestArgs t;
    // option `--req' requires an argument.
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
    EXPECT_EQ(t.a4.int_value(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"-n42"}));
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_value(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--num=42"}));
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_value(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"--num", "42"}));
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_value(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_TRUE(Parse(t.p, {"-ln42"}));
    EXPECT_TRUE(t.a3.is_set());
    EXPECT_TRUE(t.a4.is_set());
    EXPECT_EQ(t.a4.int_value(), 42);
  }
  {
    CmdlineTestArgs t;
    EXPECT_FALSE(Parse(t.p, {"--num=42z"}));
  }
  {
    CmdlineTestArgs t;
    EXPECT_FALSE(Parse(t.p, {"--num=z42"}));
  }
}

TEST(ArgparserTest, PositionalArgs) {
  {
    ArgParser p;
    p.Add("--foo").StringArgRequired();
    // Unexpected positional argument: positional
    EXPECT_FALSE(Parse(p, {"--foo", "foo value", "positional"}));
  }
  {
    ArgParser p;
    p.Add("--foo").StringArgRequired();
    p.Add("--bar");
    auto& pos = p.AddPositionalArgs();
    EXPECT_TRUE(Parse(p, {"--foo", "foo value", "--bar", "--", "positional"}));
    EXPECT_THAT(pos, ElementsAreArray({"positional"}));
  }
  {
    ArgParser p;
    p.Add("--foo").StringArgRequired();
    p.Add("--bar").StringArgRequired();
    auto& pos = p.AddPositionalArgs();
    EXPECT_TRUE(Parse(p, {"--foo=1", "--bar=2", "--"}));
    EXPECT_TRUE(pos.empty());
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    auto& pos = p.AddPositionalArgs();
    EXPECT_TRUE(Parse(p, {"--foo", "foo value", "one", "two 2", "three"}));
    EXPECT_EQ(foo.value(), "foo value");
    EXPECT_THAT(pos, ElementsAreArray({"one", "two 2", "three"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    auto& pos = p.AddPositionalArgs();
    EXPECT_TRUE(Parse(p, {"one", "--foo", "foo value", "two 2", "three"}));
    EXPECT_EQ(foo.value(), "foo value");
    EXPECT_THAT(pos, ElementsAreArray({"one", "two 2", "three"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    auto& pos = p.AddPositionalArgs();
    EXPECT_TRUE(Parse(p, {"--foo", "foo value", "--", "one"}));
    EXPECT_EQ(foo.value(), "foo value");
    EXPECT_THAT(pos, ElementsAreArray({"one"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    auto& pos = p.AddPositionalArgs();
    EXPECT_TRUE(Parse(p, {"one", "two", "three"}));
    EXPECT_FALSE(foo.is_set());
    EXPECT_THAT(pos, ElementsAreArray({"one", "two", "three"}));
  }
  {
    ArgParser p;
    Arg& foo = p.Add("--foo").StringArgRequired();
    auto& pos = p.AddPositionalArgs();
    EXPECT_TRUE(Parse(p, {"--", "one", "two", "three"}));
    EXPECT_FALSE(foo.is_set());
    EXPECT_THAT(pos, ElementsAreArray({"one", "two", "three"}));
  }
}

TEST(ArgparserTest, Dependencies) {
  {
    ArgParser p;
    auto& arg1 = p.Add("--flush");
    p.Add("--flush-timeout").Requires(arg1).NumericArgRequired();

    EXPECT_TRUE(Parse(p, {"--flush"}));
    EXPECT_TRUE(Parse(p, {"--flush", "--flush-timeout=10"}));

    // Option --flush-timeout requires --flush
    EXPECT_FALSE(Parse(p, {"--flush-timeout=10"}));
  }
  {
    ArgParser p;
    auto& arg1 = p.Add("--a");
    auto& arg2 = p.Add("--b").Requires(arg1);
    p.Add("--c").Requires(arg2);

    ASSERT_TRUE(Parse(p, {"--a"}));

    EXPECT_FALSE(Parse(p, {"--b"}));         // Option --b requires --a.
    EXPECT_FALSE(Parse(p, {"--c"}));         // Option --c requires --b.
    EXPECT_FALSE(Parse(p, {"--b", "--c"}));  // Option --b requires --a.
    EXPECT_FALSE(Parse(p, {"--a", "--c"}));  // Option --c requires --b.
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
    p.MutuallyExclusive({arg1, arg2});
    p.MutuallyExclusive({arg3, arg4, arg5});

    EXPECT_TRUE(Parse(p, {"--print-foo"}));
    EXPECT_TRUE(Parse(p, {"--print-bar"}));

    // --print-bar and --print-foo are mutually exclusive.
    EXPECT_FALSE(Parse(p, {"--print-foo", "--print-bar"}));
    EXPECT_TRUE(Parse(p, {"--print-foo", "--scan-foo"}));
    EXPECT_TRUE(Parse(p, {"--print-foo", "--scan-bar"}));

    // --scan-baz and --scan-bar are mutually exclusive.
    EXPECT_FALSE(Parse(p, {"--print-foo", "--scan-bar", "--scan-baz"}));

    // --scan-bar and --scan-foo are mutually exclusive.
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
    p.MutuallyExclusive({query, query_raw});

    p.MutuallyExclusive({g1, g2});

    EXPECT_TRUE(Parse(p, {"--time", "--buffer"}));
    EXPECT_TRUE(Parse(p, {"--query"}));
    EXPECT_TRUE(Parse(p, {"--query-raw"}));

    // --query-raw and --query are mutually exclusive.
    EXPECT_FALSE(Parse(p, {"--query", "--query-raw"}));

    // query options (--query) and record options (--time) are mutually excl...
    EXPECT_FALSE(Parse(p, {"--query", "--time"}));

    // query options (--query) and record options (--time) are mutually excl...
    EXPECT_FALSE(Parse(p, {"--time", "--query"}));

    // query options (--query) and record options (--time --buffer) are mut...
    EXPECT_FALSE(Parse(p, {"--time", "--query", "--buffer"}));

    // query options (--query-raw) and record options (--size) are mutually...
    EXPECT_FALSE(Parse(p, {"--size", "--query-raw"}));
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
    p.MutuallyExclusive({query, query_raw});

    auto& version = p.Add("--version");
    p.MutuallyExclusive({g1, g2, version});

    EXPECT_TRUE(Parse(p, {"--version"}));
    EXPECT_TRUE(Parse(p, {"--time", "--buffer"}));

    // --version and record options (--time) are mutually exclusive.
    EXPECT_FALSE(Parse(p, {"--time", "--version"}));

    // --version and query options (--query-raw) are mutually exclusive.
    EXPECT_FALSE(Parse(p, {"--version", "--query-raw"}));

    // query options (--query) and record options (--buffer) are mutually exc...
    EXPECT_FALSE(Parse(p, {"--buffer", "--query"}));
  }
}

TEST(ArgparserTest, HelpText) {
  ArgParser p;
  auto& help_sec_1 = p.AddHelpSection("General options");
  auto& help_sec_2 = p.AddHelpSection("Rare options");

  p.Add("--short-one", 'a').HelpSection(help_sec_1).Help("Does things");
  p.Add("--short-two", 'b').HelpSection(help_sec_1).Help("Does_things");
  p.Add("--no-help").HelpSection(help_sec_1);

  p.Add("--wrap-1", 'c')
      .Help(
          "This is a long description of an option that goes on the top "
          "without any group");

  p.Add("--wrap-with-absurdly-long-parameter-name", 'd')
      .Help(
          "This is a long description of an option that goes on the top "
          "without any group");

  p.Add("--wrap-with-absurdly-long-parameter-name-and-metavar", 'e')
      .Help("METAVAR",
            "This is a long description of an option that goes on the top "
            "without any group");

  p.Add("--wrap-newlines")
      .HelpSection(help_sec_2)
      .Help("This text has\na new line\nevery three words");

  p.Add("--wrap-longurl")
      .HelpSection(help_sec_2)
      .Help(
          "For more details see "
          "http://perfetto.dev/1234567890/1234567890/1234567890/1234567890/"
          "1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/"
          "1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/"
          "1234567890/1234567890/1234567890/1234567890 or also just "
          "https://docs.perfetto.dev");

  p.Add("--wrap-long")
      .HelpSection(help_sec_2)
      .Help(
          "This is a loooooooooooooooooooooooooooooooooooooooooooooooooooong "
          "description of the command");

  p.Add("--wrap-superlong")
      .HelpSection(help_sec_2)
      .Help(
          "This is another "
          "loooooooooooooooooooooooooooooooooooooooooooooooooooong "
          "ending with a word that is "
          "loooooooooooooooooooooooooooooooooooooooooooooooooooong");

  TempFile tmp_fd = base::TempFile::CreateUnlinked();
  ScopedFstream tmp_f(fdopen(tmp_fd.ReleaseFD().release(), "wb"));
  p.SetOutStreamForTesting(*tmp_f);
  Parse(p, {"--help"}, /*suppress_help=*/false);
  fseek(*tmp_f, 0, SEEK_SET);
  std::string usage;
  ASSERT_TRUE(ReadFileStream(*tmp_f, &usage));

  EXPECT_EQ(usage, R"(Usage:
  --help -h                    Show this message
  --wrap-1 -c                  This is a long description of an option that
                               goes on the top without any group
  --wrap-with-absurdly-long-parameter-name -d This is a long description of an
                               option that goes on the top without any group
  --wrap-with-absurdly-long-parameter-name-and-metavar=METAVAR -e This is a
                               long description of an option that goes on the
                               top without any group

General options:
  --short-one -a               Does things
  --short-two -b               Does_things
  --no-help

Rare options:
  --wrap-newlines              This text has
                               a new line
                               every three words
  --wrap-longurl               For more details see
                               http://perfetto.dev/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890/1234567890
                               or also just https://docs.perfetto.dev
  --wrap-long                  This is a
                               loooooooooooooooooooooooooooooooooooooooooooooooooooong
                               description of the command
  --wrap-superlong             This is another
                               loooooooooooooooooooooooooooooooooooooooooooooooooooong
                               ending with a word that is
                               loooooooooooooooooooooooooooooooooooooooooooooooooooong
)");
}

}  // namespace
}  // namespace base
}  // namespace perfetto
