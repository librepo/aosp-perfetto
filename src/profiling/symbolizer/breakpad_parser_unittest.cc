#include "test/gtest_and_gmock.h"

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/temp_file.h"
#include "src/profiling/symbolizer/breakpad_parser.h"

namespace perfetto {
namespace profiling {

namespace {

int CountSymbols(std::vector<BreakpadParser::Symbol> symbols) {
  int count = 0;
  if (symbols.empty())
    return count;
  for (auto it = symbols.begin(); it < symbols.end(); it++) {
    count++;
  }
  return count;
}

TEST(BreakpadParserTest, FileIsEmpty) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  EXPECT_EQ(parser.ParseFile(), false);
  ASSERT_TRUE(parser.symbols().empty());
  file.Unlink();
}

TEST(BreakpadParserTest, ContainsNoFuncRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  base::WriteAll(file.fd(),
                 "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
                 "FILE 0 /Applications/../MacOSX10.10.sdk/usr/include/ctype.h\n"
                 "1031 2 39 4\n"
                 "PUBLIC 313c0 0 items\n"
                 "STACK CFI 1014 .cfa: $rbp 16 +\n",
                 1000);
  EXPECT_EQ(parser.ParseFile(), true);
  ASSERT_TRUE(parser.symbols().empty());
  file.Unlink();
}

TEST(BreakpadParserTest, ContainsOneFuncRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  base::WriteAll(file.fd(),
                 "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
                 "FUNC 1010 23 0 foo\n"
                 "1031 2 39 4\n"
                 "PUBLIC 2e7c0 0 items\n",
                 1000);
  EXPECT_EQ(parser.ParseFile(), true);
  EXPECT_EQ(CountSymbols(parser.symbols()), 1);
  EXPECT_STREQ(parser.symbols()[0].symbol_name.c_str(), "foo");
  EXPECT_EQ(parser.symbols()[0].start_address, static_cast<uint64_t>(0x1010));
  file.Unlink();
}

TEST(BreakpadParserTest, ContainsManyFuncRecords) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  base::WriteAll(file.fd(),
                 "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
                 "FUNC 1010 23 0 foo\n"
                 "1031 2 39 4\n"
                 "FUNC 1040 84 0 bar\n"
                 "1040 4 44 5\n"
                 "FUNC 10d0 6b 0 baz\n",
                 1000);
  EXPECT_EQ(parser.ParseFile(), true);
  EXPECT_EQ(CountSymbols(parser.symbols()), 3);
  EXPECT_STREQ(parser.symbols()[0].symbol_name.c_str(), "foo");
  EXPECT_EQ(parser.symbols()[0].start_address, static_cast<uint64_t>(0x1010));
  EXPECT_STREQ(parser.symbols()[2].symbol_name.c_str(), "baz");
  EXPECT_EQ(parser.symbols()[2].start_address, static_cast<uint64_t>(0x10d0));
  file.Unlink();
}

TEST(BreakpadParserTest, FuncNameWithSpaces) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  base::WriteAll(file.fd(),
                 "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
                 "FUNC 1010 23 0 foo foo foo\n"
                 "1031 2 39 4\n"
                 "FUNC 1040 84 0 bar\n"
                 "1040 4 44 5\n"
                 "FUNC 10d0 6b 0 baz\n",
                 1000);
  EXPECT_EQ(parser.ParseFile(), true);
  EXPECT_EQ(CountSymbols(parser.symbols()), 3);
  EXPECT_STREQ(parser.symbols()[0].symbol_name.c_str(), "foo foo foo");
  EXPECT_EQ(parser.symbols()[0].start_address, static_cast<uint64_t>(0x1010));
  EXPECT_STREQ(parser.symbols()[2].symbol_name.c_str(), "baz");
  EXPECT_EQ(parser.symbols()[2].start_address, static_cast<uint64_t>(0x10d0));
  file.Unlink();
}

TEST(BreakpadParserTest, NonHexAddress) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  base::WriteAll(file.fd(),
                 "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
                 "FUNC foo 23 0 foo\n"
                 "1031 2 39 4\n"
                 "FUNC 1040 84 0 bar\n"
                 "1040 4 44 5\n"
                 "FUNC 10d0 6b 0 baz\n",
                 1000);
  EXPECT_EQ(parser.ParseFile(), false);
  ASSERT_TRUE(parser.symbols().empty());
  file.Unlink();
}

TEST(BreakpadParserTest, NoModuleRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  base::WriteAll(file.fd(),
                 "FUNC foo 23 0 foo\n"
                 "1031 2 39 4\n"
                 "FUNC 1040 84 0 bar\n"
                 "1040 4 44 5\n"
                 "FUNC 10d0 6b 0 baz\n",
                 1000);
  EXPECT_EQ(parser.ParseFile(), false);
  ASSERT_TRUE(parser.symbols().empty());
  file.Unlink();
}

}  // namespace
}  // namespace profiling
}  // namespace perfetto
