/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef TOOLS_TRACE_TO_TEXT_ZLIB_DECOMPRESS_H_
#define TOOLS_TRACE_TO_TEXT_ZLIB_DECOMPRESS_H_

#include <cstdint>
#include <functional>
#include <type_traits>

#include <zlib.h>

namespace perfetto {
namespace trace_to_text {

// zlib-decompression on streaming input.
// Usage:
//  - Setup the decompressor by passing a output memory-chunk consumer.
//  - `Feed(...)` memory chunk to decompressor one after another. It will
//     process the memory chunk internally and when it have something to output,
//     it will pass that on to the given consumer (callback).
//  - See `TEST(ZlibOnlineDecompress, Streaming)` to learn more.
//  - Also see `DecompressGZipFileInFileOut` for a streaming file-in-file-out
//    implementation using this utility.
// Note:
//  1. On every Feed(...) call, decompressor can call the given consumer
//     zero or more times.
//  2. Note that this interface is composible, we can wire the output stream
//     to input of another online algorithm.
//  3. Decompressor need at least 4KB memory(stack) internally.
class ZlibOnlineDecompress {
 public:
  // TODO(mohitms): Currently the content of `compressed_packet` field is
  // compressed using DEFLATE (without ZLIB/GZIP header wrappers), however
  // overall trace file (trace.gz) is compressed using GZIP. Can we unify these
  // two so that we don't have to maintain this enum ?
  enum class CompressionType {
    ZLIB,     // RFC 1950 (zlib compressed format)
    DEFLATE,  // RFC 1951 (deflate compressed format)
    GZIP,     // RFC 1952 (gzip compressed format)
  };
  using ConsumerType = std::function<void(const uint8_t*, uint32_t)>;
  ZlibOnlineDecompress(
      ConsumerType&& consumer,
      CompressionType compression_type = CompressionType::DEFLATE)
      : consumer_(std::move(consumer)), compression_type_(compression_type) {}
  void Feed(const uint8_t* data, uint32_t len);
  ZlibOnlineDecompress(const ZlibOnlineDecompress&) = delete;
  ZlibOnlineDecompress& operator=(const ZlibOnlineDecompress&) = delete;
  ~ZlibOnlineDecompress() {
    if (init_)
      inflateEnd(&stream_);
  }
  bool ok() const { return ok_; }

 private:
  z_stream stream_{};
  // z_stream will be initialized (@init_ = true) when first memblock is fed.
  bool init_ = false;
  // @ok_ = false indicates some error occured while feeding memblocks.
  // if @ok_ = false, then subsequent feed will be ignored (nop).
  bool ok_ = true;
  // Client provided consumer to call when we have some memblock to output.
  ConsumerType consumer_;
  CompressionType compression_type_;
};

}  // namespace trace_to_text
}  // namespace perfetto

#endif  // TOOLS_TRACE_TO_TEXT_ZLIB_DECOMPRESS_H_
