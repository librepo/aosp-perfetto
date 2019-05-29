/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/perfetto_cmd/packet_writer.h"

#include <array>

#include <fcntl.h>
#include <getopt.h>
#include <signal.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "perfetto/protozero/proto_utils.h"

namespace perfetto {

namespace {

using protozero::proto_utils::WriteVarInt;
using protozero::proto_utils::WriteRedundantVarInt;
using protozero::proto_utils::MakeTagLengthDelimited;
using protozero::proto_utils::kMessageLengthFieldSize;
using Preamble = std::array<char, 16>;

// ID of the |packet| field in trace.proto. Hardcoded as this we don't
// want to depend on protos/trace:lite for binary size saving reasons.
constexpr uint32_t kPacketId = 1;
// ID of |compressed_packets| in trace_packet.proto.
constexpr uint32_t kCompressedPacketsId = 49;
// ID of |compressed_data| in compressed_packets.proto.
constexpr uint32_t kCompressedDataId = 1;

// Maximum allowable size for a single packet.
const size_t kMaxPacketSize = 500 * 1024;

template <uint32_t id>
size_t GetPreamble(size_t sz, Preamble* preamble) {
  uint8_t* ptr = reinterpret_cast<uint8_t*>(preamble->data());
  constexpr uint32_t tag = MakeTagLengthDelimited(id);
  ptr = WriteVarInt(tag, ptr);
  ptr = WriteVarInt(sz, ptr);
  size_t preamble_size = reinterpret_cast<uintptr_t>(ptr) -
                         reinterpret_cast<uintptr_t>(preamble->data());
  PERFETTO_DCHECK(preamble->size() < preamble_size);
  return preamble_size;
}

}  // namespace

PacketWriter::PacketWriter() {}

PacketWriter::~PacketWriter() {}

FilePacketWriter::FilePacketWriter(base::ScopedFile fd)
    : fd_(fdopen(fd.release(), "wb")) {}

FilePacketWriter::~FilePacketWriter() {
  fflush(fd_.get());
}

bool FilePacketWriter::WritePackets(const std::vector<TracePacket>& packets) {
  for (const TracePacket& packet : packets) {
    Preamble preamble;
    size_t size = GetPreamble<kPacketId>(packet.size(), &preamble);
    if (fwrite(preamble.data(), 1, size, fd_.get()) != size)
      return false;
    for (const Slice& slice : packet.slices()) {
      if (fwrite(reinterpret_cast<const char*>(slice.start), 1, slice.size,
                 fd_.get()) != slice.size) {
        return false;
      }
    }
  }

  return true;
}

ZipPacketWriter::ZipPacketWriter(std::unique_ptr<PacketWriter> writer)
    : writer_(std::move(writer)),
      buf_(static_cast<uint8_t*>(malloc(kMaxPacketSize))),
      start_(buf_.get()),
      end_(start_ + kMaxPacketSize) {}

ZipPacketWriter::~ZipPacketWriter() {
  if (is_compressing_)
    Flush();
}

bool ZipPacketWriter::Flush() {
  PERFETTO_DCHECK(is_compressing_);

  ExpectResult(deflate(&stream_, Z_FINISH), Z_STREAM_END);

  size_t size = static_cast<size_t>(stream_.next_out - start_);
  Preamble field_hdr;
  size_t field_hdr_size = GetPreamble<kCompressedDataId>(size, &field_hdr);

  Preamble packet_hdr;
  size_t packet_hdr_size =
      GetPreamble<kCompressedPacketsId>(size + field_hdr_size, &packet_hdr);

  std::vector<TracePacket> out_packets(1);
  TracePacket& out_packet = out_packets[0];
  out_packet.AddSlice(static_cast<void*>(packet_hdr.data()), packet_hdr_size);
  out_packet.AddSlice(static_cast<void*>(field_hdr.data()), field_hdr_size);
  out_packet.AddSlice(static_cast<void*>(start_), size);

  if (!writer_->WritePackets(out_packets))
    return false;

  is_compressing_ = false;
  ExpectResult(deflateEnd(&stream_), Z_OK);
  return true;
}

bool ZipPacketWriter::WritePackets(const std::vector<TracePacket>& packets) {
  for (const TracePacket& packet : packets) {
    if (!WritePacket(packet))
      return false;
  }
  return true;
}

void ZipPacketWriter::ExpectResult(int actual_code, int expected_code) {
  if (actual_code == expected_code)
    return;
  PERFETTO_FATAL("Expected %d got %d: %s", actual_code, expected_code,
                 stream_.msg);
}

bool ZipPacketWriter::WritePacket(const TracePacket& packet) {
  // If we have already written one compressed packet, check whether we should
  // flush the buffer.
  if (is_compressing_) {
    size_t remaining = static_cast<size_t>(end_ - stream_.next_out);
    if (packet.size() * 2 > remaining) {
      if (!Flush()) {
        return false;
      }
    }
  }

  // Reinitialize the compresser if needed:
  if (!is_compressing_) {
    stream_.zalloc = Z_NULL;
    stream_.zfree = Z_NULL;
    stream_.opaque = Z_NULL;
    ExpectResult(deflateInit(&stream_, 9), Z_OK);
    is_compressing_ = true;
    stream_.next_out = start_;
    stream_.avail_out = static_cast<unsigned int>(end_ - start_);
  }

  // Compress the trace packet header:
  Preamble packet_hdr;
  size_t packet_hdr_size = GetPreamble<kPacketId>(packet.size(), &packet_hdr);

  stream_.next_in = reinterpret_cast<const uint8_t*>(packet_hdr.data());
  stream_.avail_in = static_cast<unsigned int>(packet_hdr_size);

  ExpectResult(deflate(&stream_, Z_NO_FLUSH), Z_OK);

  PERFETTO_CHECK(stream_.avail_in == 0);

  // Compress the trace packet itself:
  for (const Slice& slice : packet.slices()) {
    stream_.next_in = static_cast<const uint8_t*>(slice.start);
    stream_.avail_in = static_cast<unsigned int>(slice.size);
    ExpectResult(deflate(&stream_, Z_NO_FLUSH), Z_OK);
    PERFETTO_CHECK(stream_.avail_in == 0);
  }

  ExpectResult(deflate(&stream_, Z_SYNC_FLUSH), Z_OK);

  return true;
}

}  // namespace perfetto
