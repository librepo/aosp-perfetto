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

#include "zlib_decompress.h"

#include <type_traits>

#include <zlib.h>
#include "perfetto/base/logging.h"

namespace perfetto {
namespace trace_to_text {

void ZlibOnlineDecompress::Feed(const uint8_t* input, uint32_t len) {
  if (not ok_)
    return;
  stream_.next_in = const_cast<uint8_t*>(input);
  stream_.avail_in = len;
  int ret;
  if (not init_) {
    switch (compression_type_) {
      case CompressionType::GZIP:
        ret = inflateInit2(&stream_, 16 + MAX_WBITS);
        break;
      case CompressionType::DEFLATE:
        ret = inflateInit(&stream_);
        break;
      default:
        PERFETTO_FATAL("Not handled");
    }
    if (ret != Z_OK) {
      PERFETTO_ELOG("Error when initiliazing zlib to decompress packets");
      ok_ = false;
      return;
    }
    init_ = true;
  }
  constexpr uint32_t buffer_sizeof = 4096;
  uint8_t buffer[buffer_sizeof];
  do {
    stream_.next_out = buffer;
    stream_.avail_out = buffer_sizeof;
    ret = inflate(&stream_, Z_NO_FLUSH);
    // Z_BUF_ERROR is not really an error. It only means either out-buffer
    // is full or in-buffer is empty.. but there is nothing to worry in that
    // case, because it will pick things up in next-iteration (if out-buffer
    // is full) or in next Feed(...) of memblock (if in-buffer was
    // empty).
    if (ret != Z_STREAM_END && ret != Z_OK && ret != Z_BUF_ERROR) {
      PERFETTO_ELOG("Error when decompressing packets: %s, ret=%d",
                    (stream_.msg ? stream_.msg : ""), ret);
      ok_ = false;
      return;
    }
    uint32_t out_len = buffer_sizeof - stream_.avail_out;
    if (out_len > 0) {
      // TODO(mohitms): We could actually give it to consumer only when out
      // buffer is full and wait until then. If we choose to do that, we need
      // to ensure @next_out is not reset again.
      consumer_(buffer, out_len);
    }
  } while (ret != Z_STREAM_END);
}

}  // namespace trace_to_text
}  // namespace perfetto
