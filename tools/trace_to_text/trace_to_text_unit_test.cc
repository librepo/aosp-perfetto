#include "test/gtest_and_gmock.h"

#include "tools/trace_to_text/trace_to_text.h"

#include "perfetto/base/logging.h"
#include "tools/trace_to_text/zlib_decompress.h"

#include <zlib.h>
#include <fstream>
#include <iostream>

using std::string;

namespace perfetto {
namespace trace_to_text {

static std::string TrivialGZipCompress(const std::string& input) {
  constexpr auto buffer_len = 100000000;
  std::unique_ptr<char[]> output_ptr(new char[buffer_len]);
  char* output = output_ptr.get();
  z_stream defstream;
  defstream.zalloc = Z_NULL;
  defstream.zfree = Z_NULL;
  defstream.opaque = Z_NULL;
  defstream.avail_in = uint32_t(input.size());
  defstream.next_in =
      const_cast<Bytef*>(reinterpret_cast<const Bytef*>(input.data()));
  defstream.avail_out = buffer_len;
  defstream.next_out = reinterpret_cast<Bytef*>(output);
  deflateInit(&defstream, Z_BEST_COMPRESSION);  // GZip decompress
  deflate(&defstream, Z_FINISH);
  deflateEnd(&defstream);
  PERFETTO_CHECK(defstream.avail_out > 0);
  return std::string(output, buffer_len - defstream.avail_out);
}

// Trivially decompress using ZlibOnlineDecompress.
// It's called 'trivial' because we are feeding the entire input in one shot.
static std::string TrivialDecompress(const std::string& input) {
  string output;
  ZlibOnlineDecompress decompressor([&](const uint8_t* data, uint32_t len) {
    output.append(reinterpret_cast<const char*>(data), len);
  });
  decompressor.Feed(reinterpret_cast<const uint8_t*>(input.data()),
                    uint32_t(input.size()));
  EXPECT_TRUE(decompressor.ok());
  return output;
}

// Decompress a large GZip file using a in-memory buffer of 4KB, and write the
// decompressed output in another file.
static void DecompressGZipFileInFileOut(const std::string& input_file,
                                        const std::string& output_file) {
  std::ofstream output(output_file.c_str(), std::ios::out | std::ios::binary);
  std::ifstream input(input_file.c_str(), std::ios::binary);
  ZlibOnlineDecompress decompressor(
      [&](const uint8_t* data, uint32_t len) {
        output.write(reinterpret_cast<const char*>(data), len);
      },
      ZlibOnlineDecompress::CompressionType::GZIP);
  constexpr uint32_t buffer_sizeof = 4096;
  char buffer[buffer_sizeof];
  while (!input.eof()) {
    input.read(buffer, buffer_sizeof);
    decompressor.Feed(reinterpret_cast<const uint8_t*>(buffer),
                      uint32_t(input.gcount()));
  }
  EXPECT_FALSE(input.bad());
  EXPECT_TRUE(decompressor.ok());
}

TEST(ZlibOnlineDecompress, Basic) {
  string input = "Abc..Def..Ghi";
  string compressed = TrivialGZipCompress(input);
  EXPECT_EQ(21u, compressed.size());  // Can this be flacky in other systems ?
  string decompressed = TrivialDecompress(compressed);
  EXPECT_EQ(input, decompressed);
}

TEST(ZlibOnlineDecompress, Streaming) {
  string input = "Abc..Def..Ghi";
  string compressed = TrivialGZipCompress(input);
  string decompressed;
  auto lConsumer = [&](const uint8_t* data, uint32_t len) {
    decompressed.append(reinterpret_cast<const char*>(data), len);
  };
  ZlibOnlineDecompress decompressor(lConsumer);
  auto compressed_u8 = reinterpret_cast<const uint8_t*>(compressed.data());
  ASSERT_GT(compressed.size(), 17u);
  decompressor.Feed(compressed_u8, 7);
  decompressor.Feed(compressed_u8 + 7, 10);
  decompressor.Feed(compressed_u8 + 17, uint32_t(compressed.size()) - 17);

  EXPECT_TRUE(decompressor.ok());
  EXPECT_EQ(input, decompressed);
}

static std::string ReadFile(const std::string& file_name) {
  std::ifstream fd(file_name, std::ios::binary);
  std::stringstream buffer;
  buffer << fd.rdbuf();
  fd.close();
  return buffer.str();
}

static void WriteFile(const std::string& file_name,
                      const std::string& content) {
  std::ofstream fd(file_name, std::ios::out | std::ios::binary);
  fd.write(content.data(), std::streamsize(content.size()));
  fd.close();
}

// TODO(mohitms): Cleanup.
// TODO(mohitms): Can we keep a few trace files in repo for golden-unit-test ?
TEST(ZlibOnlineDecompress, DISABLED_TrivialCompress) {
  WriteFile("/tmp/abc.gz",
            TrivialGZipCompress(ReadFile("/tmp/example_android_trace_15s")));
}

// TODO(mohitms): Cleanup.
TEST(ZlibOnlineDecompress, DISABLED_RealFile) {
  DecompressGZipFileInFileOut("/tmp/example_android_trace_15s.gz", "/tmp/abc");
}

}  // namespace trace_to_text
}  // namespace perfetto

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
