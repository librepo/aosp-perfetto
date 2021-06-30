#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "test/gtest_and_gmock.h"

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_writer.h"
#include "perfetto/ext/base/temp_file.h"
#include "src/profiling/symbolizer/breakpad_symbolizer.h"

namespace perfetto {
namespace profiling {

namespace {
TEST(BreakpadSymbolizerTest, SymbolizedFrames) {
  base::TempDir test_dir = base::TempDir::Create();
  std::string test_dir_path = test_dir.path();
  test_dir_path.append("/");
  std::string test_file_path = test_dir_path;
  test_file_path.append("E3A0F28FBCB43C15986D8608AF1DD2380.breakpad");
  base::ScopedFile test_file =
      base::OpenFile(test_file_path, O_RDWR | O_CREAT, 0600);
  constexpr char kTestFileContents[] =
      "MODULE mac x86_64 E3A0F28FBCB43C15986D8608AF1DD2380 exif.so\n"
      "FUNC 1010 23 0 exif_byte_order_get_name()\n"
      "1031 2 39 4\n"
      "FUNC 1040 84 0 exif_content_new\n"
      "1040 4 44 5\n"
      "FUNC 10d0 6b 0 baz\n";
  constexpr size_t kTestFileLength = base::ArraySize(kTestFileContents);
  PERFETTO_PLOG("FD: %d\n", test_file.get());
  base::WriteAll(test_file.get(), kTestFileContents, kTestFileLength);
  PERFETTO_PLOG("Path: %s %s\n", test_file_path.c_str(), test_dir_path.c_str());
  setenv("BREAKPAD_SYMBOL_DIR", test_dir_path.c_str(), 0);
  const std::vector<uint64_t> addresses = {0x1010u, 0x1040u, 0x10d0u, 0x1140u};
  BreakpadSymbolizer symbolizer;
  std::vector<std::vector<SymbolizedFrame>> frames = symbolizer.Symbolize(
      "mapping", "E3A0F28FBCB43C15986D8608AF1DD2380", 0, addresses);
  ASSERT_EQ(frames.size(), 4u);
  EXPECT_EQ(frames[0][0].function_name, "exif_byte_order_get_name()");
  EXPECT_EQ(frames[1][0].function_name, "exif_content_new");
  unsetenv("BREAKPAD_SYMBOL_DIR");
}

}  // namespace

}  // namespace profiling
}  // namespace perfetto
