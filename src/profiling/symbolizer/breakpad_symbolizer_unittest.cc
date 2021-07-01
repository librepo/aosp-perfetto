#include <stdlib.h>

#include "test/gtest_and_gmock.h"

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/temp_file.h"
#include "src/profiling/symbolizer/breakpad_symbolizer.h"

namespace perfetto {
namespace profiling {

namespace {

TEST(BreakpadSymbolizerTest, TestFail) {
  const std::string kBadFilePath = "/bad/file/path";
  BreakpadSymbolizer symbolizer;
  symbolizer.SetFileForTesting(kBadFilePath);
  std::vector<uint64_t> addresses = {0x1010u, 0x1040u, 0x10d0u, 0x1140u};
  std::vector<std::vector<SymbolizedFrame>> frames =
      symbolizer.Symbolize("mapping", "build", 0, addresses);
  EXPECT_TRUE(frames.empty());
}

TEST(BreakpadSymbolizerTest, SymbolFrames) {
  base::TempFile test_file = base::TempFile::Create();
  ASSERT_TRUE(*test_file);
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 exif_byte_order_get_name\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 exif_content_new\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 exif_content_new_mem()\n"
      "1120 4 44 5\n"
      "FUNC 1140 6b 0 exif_content()\n";
  constexpr ssize_t kTestFileLength = base::ArraySize(kTestFileContents);
  ssize_t written =
      base::WriteAll(test_file.fd(), kTestFileContents, kTestFileLength);
  ASSERT_EQ(written, kTestFileLength);
  BreakpadSymbolizer symbolizer;
  symbolizer.SetFileForTesting(test_file.path());
  std::vector<uint64_t> addresses = {0x1010u, 0x1040u, 0x10d0u, 0x1140u};
  std::vector<std::vector<SymbolizedFrame>> frames =
      symbolizer.Symbolize("mapping", "build", 0, addresses);
  ASSERT_EQ(frames.size(), 4u);
  EXPECT_EQ(frames[0][0].function_name, "exif_byte_order_get_name");
  EXPECT_EQ(frames[1][0].function_name, "exif_content_new");
  EXPECT_EQ(frames[2][0].function_name, "exif_content_new_mem()");
}

}  // namespace
}  // namespace profiling
}  // namespace perfetto
