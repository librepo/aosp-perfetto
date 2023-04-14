#include "src/tracing/core/compressor.h"

#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/tracing/core/tracing_service_impl.h"

namespace perfetto {

namespace {
constexpr size_t kSliceSize = TracingServiceImpl::kMaxTracePacketSliceSize;

struct Preamble {
  unsigned size;
  std::array<uint8_t, 16> buf;
};

template <uint32_t id>
Preamble GetPreamble(size_t sz) {
  Preamble preamble;
  uint8_t* ptr = preamble.buf.data();
  constexpr uint32_t tag = protozero::proto_utils::MakeTagLengthDelimited(id);
  ptr = protozero::proto_utils::WriteVarInt(tag, ptr);
  ptr = protozero::proto_utils::WriteVarInt(sz, ptr);
  preamble.size = static_cast<unsigned int>(
      reinterpret_cast<uintptr_t>(ptr) -
      reinterpret_cast<uintptr_t>(preamble.buf.data()));
  PERFETTO_DCHECK(preamble.size < preamble.buf.size());
  return preamble;
}

Slice PreambleToSlice(const Preamble& preamble) {
  Slice slice = Slice::Allocate(preamble.size);
  memcpy(slice.own_data(), preamble.buf.data(), preamble.size);
  return slice;
}

}  // namespace

Compressor::Compressor() {
  memset(&stream_, 0, sizeof(stream_));
  int status = deflateInit(&stream_, 6);
  if (deflateInit(&stream_, 6) != Z_OK) {
    PERFETTO_ELOG("deflateInit failure: %d", status);
    return;
  }
}

void Compressor::PushPacket(const TracePacket& packet) {
  Preamble preamble =
      GetPreamble<protos::pbzero::Trace::kPacketFieldNumber>(packet.size());
  PushData(preamble.buf.data(), preamble.size);
  for (const Slice& slice : packet.slices()) {
    PushData(slice.start, static_cast<unsigned int>(slice.size));
  }
}

void Compressor::PushData(const void* data, unsigned int size) {
  stream_.next_in = const_cast<Bytef*>(static_cast<const Bytef*>(data));
  stream_.avail_in = static_cast<uInt>(size);
  while (stream_.avail_in != 0) {
    if (stream_.avail_out == 0) {
      if (last_slice_) {
        total_new_slices_size_ += kSliceSize;
        new_slices_.push_back(
            Slice::TakeOwnership(std::move(last_slice_), kSliceSize));
      }
      last_slice_ = std::make_unique<uint8_t[]>(kSliceSize);
      stream_.next_out = reinterpret_cast<Bytef*>(last_slice_.get());
      stream_.avail_out = kSliceSize;
    }
    deflate(&stream_, Z_NO_FLUSH);
  }
}

TracePacket Compressor::Finish() {
  FlushOutput();
  total_new_slices_size_ += kSliceSize - stream_.avail_out;
  new_slices_.push_back(Slice::TakeOwnership(std::move(last_slice_),
                                             kSliceSize - stream_.avail_out));

  TracePacket packet;
  packet.AddSlice(PreambleToSlice(
      GetPreamble<protos::pbzero::TracePacket::kCompressedPacketsFieldNumber>(
          total_new_slices_size_)));
  for (auto& slice : new_slices_) {
    packet.AddSlice(std::move(slice));
  }
  return packet;
}

void Compressor::FlushOutput() {
  int status = deflate(&stream_, Z_FINISH);
  while (status != Z_STREAM_END) {
    if (last_slice_) {
      total_new_slices_size_ += kSliceSize - stream_.avail_out;
      new_slices_.push_back(Slice::TakeOwnership(
          std::move(last_slice_), kSliceSize - stream_.avail_out));
    }
    last_slice_ = std::make_unique<uint8_t[]>(kSliceSize);
    stream_.next_out = reinterpret_cast<Bytef*>(last_slice_.get());
    stream_.avail_out = kSliceSize;
    status = deflate(&stream_, Z_FINISH);
  }
}

void CompressFn(std::vector<TracePacket>* packets) {
  Compressor stream;

  for (const TracePacket& packet : *packets) {
    stream.PushPacket(packet);
  }

  TracePacket packet = stream.Finish();

  packets->clear();
  packets->push_back(std::move(packet));
}

}  // namespace perfetto
