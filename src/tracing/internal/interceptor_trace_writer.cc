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

#include "perfetto/c_sdk/length_buf.h"
#include "perfetto/ext/tracing/core/trace_writer.h"
#include "perfetto/protozero/scattered_stream_writer.h"
#include "perfetto/protozero/static_buffer.h"

namespace perfetto {
namespace internal {

// static
std::atomic<uint32_t> InterceptorTraceWriter::next_sequence_id_{};

InterceptorTraceWriter::InterceptorTraceWriter(
    std::unique_ptr<InterceptorBase::ThreadLocalState> tls,
    InterceptorBase::TracePacketCallback packet_callback,
    DataSourceStaticState* static_state,
    uint32_t instance_index)
    : tls_(std::move(tls)),
      packet_callback_(std::move(packet_callback)),
      shb_(4096, 4096),
      writer_(&shb_),
      static_state_(static_state),
      instance_index_(instance_index),
      sequence_id_(++next_sequence_id_) {
  shb_.set_writer(&writer_);
  cur_packet_.Reset(&writer_);
}

InterceptorTraceWriter::~InterceptorTraceWriter() = default;

protozero::MessageHandle<protos::pbzero::TracePacket>
InterceptorTraceWriter::NewTracePacket() {
  NewRawTracePacket(cur_packet_.mutable_buf());

  TraceWriter::TracePacketHandle packet(&cur_packet_);
  return packet;
}

struct protozero_stream_writer* InterceptorTraceWriter::NewRawTracePacket(
    struct protozero_length_buf* buf) {
  Flush();

  protozero_length_buf_init(buf);

  uint8_t field[32];
  protozero::StaticBuffered<protos::pbzero::TracePacket> packet(field,
                                                                sizeof(field));

  packet->set_trusted_packet_sequence_id(sequence_id_);

  const size_t size = packet.Finalize();
  protozero_stream_writer_append_bytes(writer_.mutable_writer(), field, size);
  buf->size += size;

  return writer_.mutable_writer();
}

void InterceptorTraceWriter::Flush(std::function<void()> callback) {
  if (!shb_.slices().empty()) {
    InterceptorBase::TracePacketCallbackArgs args{};
    args.static_state = static_state_;
    args.instance_index = instance_index_;
    args.tls = tls_.get();

    cur_packet_.Finalize();
    const auto& slices = shb_.GetSlices();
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
      auto stitched_data = shb_.StitchSlices();
      args.packet_data =
          protozero::ConstBytes{stitched_data.data(), stitched_data.size()};
      bytes_written_ += static_cast<uint64_t>(stitched_data.size());
      packet_callback_(std::move(args));
    }
    shb_.Reset();
    writer_.Reset(protozero::ContiguousMemoryRange{});
    cur_packet_.Reset(&writer_);
  }
  if (callback)
    callback();
}

uint64_t InterceptorTraceWriter::written() const {
  return bytes_written_;
}

}  // namespace internal
}  // namespace perfetto
