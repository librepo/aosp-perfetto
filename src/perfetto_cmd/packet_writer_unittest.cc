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

#include <string.h>
#include <unistd.h>

#include <random>

#include <zlib.h>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "perfetto/base/file_utils.h"
#include "perfetto/base/scoped_file.h"
#include "perfetto/base/temp_file.h"

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace/test_event.pbzero.h"
#include "perfetto/trace/trace.pb.h"
#include "perfetto/trace/trace_packet.pb.h"
#include "perfetto/trace/trace_packet.pbzero.h"
#include "perfetto/tracing/core/trace_packet.h"
#include "src/perfetto_cmd/packet_writer.h"

namespace perfetto {
namespace {

using TracePacketZero = protos::pbzero::TracePacket;

template <typename F>
TracePacket CreateTracePacket(F f) {
  protozero::HeapBuffered<protos::pbzero::TracePacket> msg;
  f(msg.get());
  msg->Finalize();
  std::vector<uint8_t> buf = msg.SerializeAsArray();
  Slice slice = Slice::Allocate(buf.size());
  memcpy(slice.own_data(), buf.data(), buf.size());
  perfetto::TracePacket packet;
  packet.AddSlice(std::move(slice));
  return packet;
}

std::string doInflate(const std::string& data) {
  // Continully double the buffer size until we manage to decode.
  for (size_t sz = data.size();; sz *= 2) {
    std::vector<uint8_t> buf;
    buf.resize(sz);
    z_stream stream;
    stream.zalloc = Z_NULL;
    stream.zfree = Z_NULL;
    stream.opaque = Z_NULL;
    stream.avail_in = static_cast<unsigned int>(data.size());
    stream.next_in = reinterpret_cast<uint8_t*>(const_cast<char*>(data.data()));
    stream.avail_out = static_cast<unsigned int>(buf.size());
    stream.next_out = buf.data();
    EXPECT_EQ(inflateInit(&stream), Z_OK);
    int ret = inflate(&stream, Z_FINISH);
    if (ret == Z_BUF_ERROR)
      continue;
    EXPECT_EQ(ret, Z_STREAM_END);
    return std::string(reinterpret_cast<char*>(buf.data()),
                       static_cast<size_t>(stream.next_out - buf.data()));
  }
}

TEST(PacketWriter, FilePacketWriter) {
  base::TempFile f = base::TempFile::Create();
  {
    base::ScopedFile fout(dup(f.fd()));
    FilePacketWriter writer(std::move(fout));

    std::vector<perfetto::TracePacket> packets;

    packets.push_back(CreateTracePacket([](TracePacketZero* msg) {
      auto* for_testing = msg->set_for_testing();
      for_testing->set_str("abc");
    }));

    EXPECT_TRUE(writer.WritePackets(std::move(packets)));
  }

  lseek(f.fd(), 0, SEEK_SET);
  std::string s;
  EXPECT_TRUE(base::ReadFileDescriptor(f.fd(), &s));
  EXPECT_GT(s.size(), 0);

  protos::Trace trace;
  EXPECT_TRUE(trace.ParseFromString(s));
  EXPECT_EQ(trace.packet().Get(0).for_testing().str(), "abc");
}

TEST(PacketWriter, GzipPacketWriter) {
  base::TempFile f = base::TempFile::Create();
  {
    base::ScopedFile fout(dup(f.fd()));
    GzipPacketWriter writer(std::unique_ptr<FilePacketWriter>(
        new FilePacketWriter(std::move(fout))));

    std::vector<perfetto::TracePacket> packets;

    packets.push_back(CreateTracePacket([](TracePacketZero* msg) {
      auto* for_testing = msg->set_for_testing();
      for_testing->set_str("abc");
    }));

    EXPECT_TRUE(writer.WritePackets(std::move(packets)));
  }

  std::string s;
  lseek(f.fd(), 0, SEEK_SET);
  EXPECT_TRUE(base::ReadFileDescriptor(f.fd(), &s));
  EXPECT_GT(s.size(), 0);

  protos::Trace trace;
  EXPECT_TRUE(trace.ParseFromString(s));

  const std::string& data =
      trace.packet().Get(0).compressed_packets().compressed_data();
  EXPECT_GT(data.size(), 0);

  protos::Trace subtrace;
  EXPECT_TRUE(subtrace.ParseFromString(doInflate(data)));
  EXPECT_EQ(subtrace.packet().Get(0).for_testing().str(), "abc");
}

TEST(PacketWriter, GzipPacketWriter_Empty) {
  base::TempFile f = base::TempFile::Create();
  {
    base::ScopedFile fout(dup(f.fd()));
    GzipPacketWriter writer(std::unique_ptr<FilePacketWriter>(
        new FilePacketWriter(std::move(fout))));
  }

  EXPECT_EQ(lseek(f.fd(), 0, SEEK_END), 0);
}

TEST(PacketWriter, GzipPacketWriter_EmptyWithEmptyWrite) {
  base::TempFile f = base::TempFile::Create();
  {
    base::ScopedFile fout(dup(f.fd()));
    GzipPacketWriter writer(std::unique_ptr<FilePacketWriter>(
        new FilePacketWriter(std::move(fout))));
    writer.WritePackets(std::vector<TracePacket>());
    writer.WritePackets(std::vector<TracePacket>());
    writer.WritePackets(std::vector<TracePacket>());
  }

  EXPECT_EQ(lseek(f.fd(), 0, SEEK_END), 0);
}

TEST(PacketWriter, GzipPacketWriter_ShouldCompress) {
  base::TempFile f = base::TempFile::Create();

  size_t uncompressed_size = 0;

  {
    base::ScopedFile fout(dup(f.fd()));
    GzipPacketWriter writer(std::unique_ptr<FilePacketWriter>(
        new FilePacketWriter(std::move(fout))));

    for (size_t i = 0; i < 200; i++) {
      std::vector<perfetto::TracePacket> packets;

      packets.push_back(CreateTracePacket([](TracePacketZero* msg) {
        auto* for_testing = msg->set_for_testing();
        for_testing->set_str("abcdefghijklmn");
      }));

      packets.push_back(CreateTracePacket([](TracePacketZero* msg) {
        auto* for_testing = msg->set_for_testing();
        for_testing->set_str("abcdefghijklmn");
      }));

      for (const TracePacket& packet : packets)
        uncompressed_size += packet.size();

      EXPECT_TRUE(writer.WritePackets(std::move(packets)));
    }
  }

  std::string s;
  EXPECT_LT(lseek(f.fd(), 0, SEEK_END), uncompressed_size);
  lseek(f.fd(), 0, SEEK_SET);
  EXPECT_TRUE(base::ReadFileDescriptor(f.fd(), &s));
  EXPECT_GT(s.size(), 0);

  protos::Trace trace;
  EXPECT_TRUE(trace.ParseFromString(s));

  size_t packet_count = 0;
  for (const auto& packet : trace.packet()) {
    const std::string& data = packet.compressed_packets().compressed_data();
    EXPECT_GT(data.size(), 0);
    EXPECT_LT(data.size(), 500 * 1024);
    protos::Trace subtrace;
    EXPECT_TRUE(subtrace.ParseFromString(doInflate(data)));
    for (const auto& subpacket : subtrace.packet()) {
      packet_count++;
      EXPECT_EQ(subpacket.for_testing().str(), "abcdefghijklmn");
    }
  }

  EXPECT_EQ(packet_count, 200 * 2);
}

TEST(PacketWriter, GzipPacketWriter_ShouldSplitPackets) {
  base::TempFile f = base::TempFile::Create();

  std::minstd_rand0 rnd(0);
  std::uniform_int_distribution<> dist(0, 255);
  auto randomString = [&dist, &rnd]() {
    std::string s;
    s.resize(1024);
    for (size_t i = 0; i < s.size(); i++)
      s[i] = static_cast<char>(dist(rnd));
    return s;
  };

  {
    base::ScopedFile fout(dup(f.fd()));
    GzipPacketWriter writer(std::unique_ptr<FilePacketWriter>(
        new FilePacketWriter(std::move(fout))));

    for (uint32_t i = 0; i < 1000; i++) {
      std::vector<perfetto::TracePacket> packets;

      std::string s = randomString();

      packets.push_back(CreateTracePacket([i, &s](TracePacketZero* msg) {
        auto* for_testing = msg->set_for_testing();
        for_testing->set_seq_value(i);
        for_testing->set_str(s.data(), s.size());
      }));

      EXPECT_TRUE(writer.WritePackets(std::move(packets)));
    }
  }

  std::string s;
  lseek(f.fd(), 0, SEEK_SET);
  EXPECT_TRUE(base::ReadFileDescriptor(f.fd(), &s));
  EXPECT_GT(s.size(), 0);

  protos::Trace trace;
  EXPECT_TRUE(trace.ParseFromString(s));

  size_t packet_count = 0;
  for (const auto& packet : trace.packet()) {
    const std::string& data = packet.compressed_packets().compressed_data();
    EXPECT_GT(data.size(), 0);
    EXPECT_LT(data.size(), 500 * 1024);
    protos::Trace subtrace;
    EXPECT_TRUE(subtrace.ParseFromString(doInflate(data)));
    for (const auto& subpacket : subtrace.packet()) {
      EXPECT_EQ(subpacket.for_testing().seq_value(), packet_count++);
    }
  }

  EXPECT_EQ(packet_count, 1000);
}

}  // namespace
}  // namespace perfetto
