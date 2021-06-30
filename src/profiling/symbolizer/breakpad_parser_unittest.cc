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
  EXPECT_TRUE(parser.symbols_for_testing().empty());
}

TEST(BreakpadParserTest, FileNotOpened) {
  constexpr char kFakeFilePath[] = "bad/file/path";
  BreakpadParser parser(kFakeFilePath);
  EXPECT_FALSE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols_for_testing().empty());
}

TEST(BreakpadParserTest, ContainsNoFuncRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FILE 0 /Applications/../MacOSX10.10.sdk/usr/include/ctype.h\n"
      "1031 2 39 4\n"
      "PUBLIC 313c0 0 items\n"
      "STACK CFI 1014 .cfa: $rbp 16 +\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols_for_testing().empty());
}

TEST(BreakpadParserTest, ContainsOneFuncRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo::bar()\n"
      "1031 2 39 4\n"
      "PUBLIC 2e7c0 0 items\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 1u);
  EXPECT_STREQ(parser.symbols_for_testing()[0].symbol_name.c_str(),
               "foo::bar()");
  EXPECT_EQ(parser.symbols_for_testing()[0].start_address,
            static_cast<uint64_t>(0x1010));
}

TEST(BreakpadParserTest, ContainsManyFuncRecords) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo_foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar_1\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz_baz()\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 3u);
  EXPECT_STREQ(parser.symbols_for_testing()[0].symbol_name.c_str(), "foo_foo");
  EXPECT_EQ(parser.symbols_for_testing()[0].start_address,
            static_cast<uint64_t>(0x1010));
  EXPECT_EQ(parser.symbols_for_testing()[0].function_size, 35u);
  EXPECT_STREQ(parser.symbols_for_testing()[1].symbol_name.c_str(), "bar_1");
  EXPECT_EQ(parser.symbols_for_testing()[1].start_address,
            static_cast<uint64_t>(0x1040));
  EXPECT_EQ(parser.symbols_for_testing()[1].function_size, 132u);
  EXPECT_STREQ(parser.symbols_for_testing()[2].symbol_name.c_str(),
               "baz_baz()");
  EXPECT_EQ(parser.symbols_for_testing()[2].start_address,
            static_cast<uint64_t>(0x10d0));
  EXPECT_EQ(parser.symbols_for_testing()[2].function_size, 107u);
}

TEST(BreakpadParserTest, OptionalArgument) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC m 1010 23 0 foo_foo()\n"
      "1031 2 39 4\n"
      "FUNC m 1040 84 0 bar_1\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  size_t written = static_cast<size_t>(
      base::WriteAll(file.fd(), kTestFileContents, kTestFileLength));
  ASSERT_EQ(written, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 2u);
  EXPECT_STREQ(parser.symbols_for_testing()[0].symbol_name.c_str(),
               "foo_foo()");
  EXPECT_EQ(parser.symbols_for_testing()[0].start_address,
            static_cast<uint64_t>(0x1010));
  EXPECT_STREQ(parser.symbols_for_testing()[1].symbol_name.c_str(), "bar_1");
  EXPECT_EQ(parser.symbols_for_testing()[1].start_address,
            static_cast<uint64_t>(0x1040));
}

TEST(BreakpadParserTest, FuncNameWithSpaces) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo foo foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 3u);
  EXPECT_STREQ(parser.symbols_for_testing()[0].symbol_name.c_str(),
               "foo foo foo");
  EXPECT_EQ(parser.symbols_for_testing()[0].start_address,
            static_cast<uint64_t>(0x1010));
  EXPECT_STREQ(parser.symbols_for_testing()[2].symbol_name.c_str(), "baz");
  EXPECT_EQ(parser.symbols_for_testing()[2].start_address,
            static_cast<uint64_t>(0x10d0));
}

TEST(BreakpadParserTest, NonHexAddress) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC foo 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_FALSE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols_for_testing().empty());
}

TEST(BreakpadParserTest, NoModuleRecord) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  constexpr char kTestFileContents[] =
      "FUNC foo 23 0 foo()\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_FALSE(parser.ParseFile());
  EXPECT_TRUE(parser.symbols_for_testing().empty());
}

TEST(BreakpadParserTest, GivenStartAddr) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  const char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "10b6 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n"
      "1136 4 44 5\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 3u);
  EXPECT_EQ(*parser.GetSymbol(0x1010U), "foo");
  EXPECT_EQ(*parser.GetSymbol(0x10d0U), "baz");
}

TEST(BreakpadParserTest, GivenAddrInRange) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  // Each FUNC record is followed by the address where the function ends.
  const char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "10b6 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n"
      "1136 4 44 5\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 3u);
  EXPECT_EQ(*parser.GetSymbol(0x1030U), "foo");
  EXPECT_EQ(*parser.GetSymbol(0x10c0U), "bar");
}

TEST(BreakpadParserTest, AddrTooLow) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  // Each FUNC record is followed by the address where the function ends.
  const char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "10b6 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n"
      "1136 4 44 5\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 3u);
  EXPECT_FALSE(parser.GetSymbol(0x1000U));
}

TEST(BreakpadParserTest, AddrTooHigh) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  // Each FUNC record is followed by the address where the function ends.
  const char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "10b6 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n"
      "1136 4 44 5\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 3u);
  EXPECT_FALSE(parser.GetSymbol(0x3000U));
}

TEST(BreakpadParserTest, AddrBetweenFunctions) {
  base::TempFile file = base::TempFile::Create();
  BreakpadParser parser(file.path());
  // Each FUNC record is followed by the address where the function ends.
  const char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 foo\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 bar\n"
      "10b6 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n"
      "1136 4 44 5\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  base::WriteAll(file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_TRUE(parser.ParseFile());
  ASSERT_EQ(parser.symbols_for_testing().size(), 3u);
  EXPECT_FALSE(parser.GetSymbol(0x1036U));
}

}  // namespace
}  // namespace profiling
}  // namespace perfetto
