/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef SRC_TRACING_CORE_ZLIB_COMPRESSOR_H_
#define SRC_TRACING_CORE_ZLIB_COMPRESSOR_H_

#include <cstddef>
#include <memory>
#include <vector>

#include <zlib.h>

#include "perfetto/ext/tracing/core/slice.h"
#include "perfetto/ext/tracing/core/trace_packet.h"

namespace perfetto {

// A compressor for `TracePacket`s that uses zlib. The class is exposed for
// testing.
class ZlibCompressor {
 public:
  ZlibCompressor();
  ~ZlibCompressor();

  void PushPacket(const TracePacket& packet);

  size_t output_size() const { return total_new_slices_size_; }

  TracePacket Finish();

  // Matches TracingServiceImpl::kMaxTracePacketSliceSize
  static constexpr size_t kSliceSize = 128 * 1024 - 512;

 private:
  void PushData(const void* data, unsigned int size);
  void NewSlice();

  z_stream stream_;
  size_t total_new_slices_size_ = 0;
  std::vector<Slice> new_slices_;
  std::unique_ptr<uint8_t[]> last_slice_;
};

void ZlibCompressFn(std::vector<TracePacket>*);

}  // namespace perfetto

#endif  // SRC_TRACING_CORE_ZLIB_COMPRESSOR_H_
