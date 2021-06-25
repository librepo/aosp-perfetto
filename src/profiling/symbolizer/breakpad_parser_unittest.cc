#include "test/gtest_and_gmock.h"

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/temp_file.h"
#include "src/profiling/symbolizer/breakpad_parser.h"

namespace perfetto {
namespace profiling {

namespace {

TEST(BreakpadParserTest, FileIsEmpty) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  ASSERT_TRUE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols().empty());
}

TEST(BreakpadParserTest, FileNotOpened) {
  const std::string fake_file = "bad/file/path";
  BreakpadParser parser(fake_file);
  EXPECT_FALSE(parser.ParseFile());
}

TEST(BreakpadParserTest, ContainsNoFuncRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FILE 0 /Applications/../MacOSX10.10.sdk/usr/include/ctype.h\n"
      "1031 2 39 4\n"
      "PUBLIC 313c0 0 items\n"
      "STACK CFI 1014 .cfa: $rbp 16 +\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  ASSERT_TRUE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols().empty());
}

TEST(BreakpadParserTest, ContainsOneFuncRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo::bar()\n"
      "1031 2 39 4\n"
      "PUBLIC 2e7c0 0 items\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols().size(), 1u);
  EXPECT_STREQ(parser.symbols()[0].symbol_name.c_str(), "foo::bar()");
  EXPECT_EQ(parser.symbols()[0].start_address, static_cast<uint64_t>(0x1010));
}

TEST(BreakpadParserTest, ContainsManyFuncRecords) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo_foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar_1\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz_baz()\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols().size(), 3u);
  EXPECT_STREQ(parser.symbols()[0].symbol_name.c_str(), "foo_foo");
  EXPECT_EQ(parser.symbols()[0].start_address, static_cast<uint64_t>(0x1010));
  EXPECT_EQ(parser.symbols()[0].function_size, 35u);
  EXPECT_STREQ(parser.symbols()[1].symbol_name.c_str(), "bar_1");
  EXPECT_EQ(parser.symbols()[1].start_address, static_cast<uint64_t>(0x1040));
  EXPECT_EQ(parser.symbols()[1].function_size, 132u);
  EXPECT_STREQ(parser.symbols()[2].symbol_name.c_str(), "baz_baz()");
  EXPECT_EQ(parser.symbols()[2].start_address, static_cast<uint64_t>(0x10d0));
  EXPECT_EQ(parser.symbols()[2].function_size, 107u);
}

TEST(BreakpadParserTest, OptionalArgument) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC m 1010 23 0 foo_foo()\n"
      "1031 2 39 4\n"
      "FUNC m 1040 84 0 bar_1\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols().size(), 2u);
  EXPECT_STREQ(parser.symbols()[0].symbol_name.c_str(), "foo_foo()");
  EXPECT_EQ(parser.symbols()[0].start_address, 0x1010U);
  EXPECT_STREQ(parser.symbols()[1].symbol_name.c_str(), "bar_1");
  EXPECT_EQ(parser.symbols()[1].start_address, 0x1040U);
}

TEST(BreakpadParserTest, FuncNameWithSpaces) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo foo foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols().size(), 3u);
  EXPECT_STREQ(parser.symbols()[0].symbol_name.c_str(), "foo foo foo");
  EXPECT_EQ(parser.symbols()[0].start_address, static_cast<uint64_t>(0x1010));
  EXPECT_STREQ(parser.symbols()[2].symbol_name.c_str(), "baz");
  EXPECT_EQ(parser.symbols()[2].start_address, static_cast<uint64_t>(0x10d0));
}

TEST(BreakpadParserTest, NonHexAddress) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC foo 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  ASSERT_FALSE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols().empty());
}

TEST(BreakpadParserTest, NoModuleRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "FUNC foo 23 0 foo()\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  ASSERT_FALSE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols().empty());
}

TEST(BreakpadParserTest, GivenStartAddr) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  EXPECT_EQ(parser.ParseFile(), true);
  ASSERT_EQ(parser.symbols().size(), 3u);
  std::string sym_name = "foo";
  uint64_t address = 0x1010U;
  base::Optional<std::string> symbol_name = parser.GetSymbol(address);
  EXPECT_EQ(*symbol_name, sym_name);
}

TEST(BreakpadParserTest, GivenAddrInRange) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char* test_string =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  size_t test_string_length = strlen(test_string);
  base::WriteAll(file.fd(), test_string, test_string_length);
  EXPECT_EQ(parser.ParseFile(), true);
  ASSERT_EQ(parser.symbols().size(), 3u);
  std::string sym_name = "foo";
  uint64_t address = 0x1030U;
  base::Optional<std::string> symbol_name = parser.GetSymbol(address);
  EXPECT_EQ(*symbol_name, sym_name);
  sym_name = "bar";
  address = 0x10c0U;
  symbol_name = parser.GetSymbol(address);
  EXPECT_EQ(*symbol_name, sym_name);
}

}  // namespace
}  // namespace profiling
}  // namespace perfetto
