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

    cur_packet_->Finalize();
    auto& shb = cur_packet_.scattered_heap_buffer();

    shb.AdjustUsedSizeOfCurrentSlice();
    if (shb.slices().size() == 1) {
      // Fast path: the current packet fits into a single slice.
      auto slice_range = shb.slices().begin()->GetUsedRange();
      protozero::ConstBytes range{
          slice_range.begin,
          static_cast<size_t>(slice_range.end - slice_range.begin)};
      bytes_written_ += static_cast<uint64_t>(range.size);
      args.ranges = &range;
      args.num_ranges = 1u;
      packet_callback_(std::move(args));
    } else {
      // Fallback: report multiple slices.
      std::unique_ptr<protozero::ConstBytes> ranges(
          new protozero::ConstBytes[shb.slices().size()]);
      for (size_t i = 0; i < shb.slices().size(); i++) {
        const auto& slice = shb.slices()[i];
        auto slice_range = slice.GetUsedRange();
        ranges.get()[i] = protozero::ConstBytes{
            slice_range.begin,
            static_cast<size_t>(slice_range.end - slice_range.begin)};
        bytes_written_ += static_cast<uint64_t>(ranges.get()[i].size);
      }
      args.ranges = ranges.get();
      args.num_ranges = shb.slices().size();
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
