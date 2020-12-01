/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "perfetto/tracing/internal/interceptor_trace_writer.h"

#include "perfetto/ext/tracing/core/trace_writer.h"

namespace perfetto {
namespace internal {

InterceptorTraceWriter::~InterceptorTraceWriter() = default;

protozero::MessageHandle<protos::pbzero::TracePacket>
InterceptorTraceWriter::NewTracePacket() {
  Flush();
  return TraceWriter::TracePacketHandle(cur_packet_.get());
}

void InterceptorTraceWriter::Flush(std::function<void()> callback) {
  if (!cur_packet_.empty()) {
    InterceptorBase::TracePacketCallbackArgs args{};
    args.static_state = static_state_;
    args.instance_index = instance_index_;
    args.tls = tls_.get();

    auto& slices = cur_packet_.GetSlices();
    if (slices.size() == 1) {
      // Fast path: the current packet fits into a single slice.
      auto slice_range = slices.begin()->GetUsedRange();
      args.packet_data = protozero::ConstBytes{
          slice_range.begin,
          static_cast<size_t>(slice_range.end - slice_range.begin)};
      bytes_written_ += static_cast<uint64_t>(args.packet_data.size);
      packet_callback_(std::move(args));
    } else {
      // Fallback: stitch together multiple slices.
      size_t stitched_size = 0u;
      for (size_t i = 0; i < slices.size(); i++)
        stitched_size += slice.size() - slice.unused_bytes();

      std::unique_ptr<uint8_t[]> stitched_data(new uint8_t[stitched_size]);
      uint8_t* write_ptr = stitched_data.get();
      for (const auto& slice : slices) {
        auto slice_range = slice.GetUsedRange();
        size_t range_size =
            static_cast<size_t>(slice_range.end - slice_range.begin);
        memcpy(write_ptr, slice_range.begin, range_size);
        write_ptr += range_size;
      }
      args.packet_data =
          protozero::ConstBytes{stitched_data.get(), stitched_size};
      bytes_written_ += static_cast<uint64_t>(stitched_size);
      packet_callback_(std::move(args));
    }
    cur_packet_.Reset();
  }
  if (callback)
    callback();
}

uint64_t InterceptorTraceWriter::written() const {
  return bytes_written_;
}

}  // namespace internal
}  // namespace perfetto
