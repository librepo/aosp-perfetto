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

#ifndef SRC_PERFETTO_CMD_PACKET_WRITER_H_
#define SRC_PERFETTO_CMD_PACKET_WRITER_H_

#include <vector>

#include <zlib.h>

#include "perfetto/base/scoped_file.h"
#include "perfetto/base/utils.h"
#include "perfetto/tracing/core/trace_packet.h"

namespace perfetto {

class PacketWriter {
 public:
  PacketWriter();
  virtual ~PacketWriter();
  virtual bool WritePackets(const std::vector<TracePacket>& packets) = 0;
};

class FilePacketWriter : public PacketWriter {
 public:
  FilePacketWriter(base::ScopedFile fd);
  ~FilePacketWriter() override;
  bool WritePackets(const std::vector<TracePacket>& packets) override;

 private:
  base::ScopedFstream fd_;
};

class ZipPacketWriter : public PacketWriter {
 public:
  ZipPacketWriter(std::unique_ptr<PacketWriter>);
  ~ZipPacketWriter() override;
  bool WritePackets(const std::vector<TracePacket>& packets) override;

 private:
  bool WritePacket(const TracePacket& packet);
  void ExpectResult(int actual_code, int expected_code);
  bool Flush();
  void Deflate(const char* ptr, size_t size);
  void Deflate(const void* ptr, size_t size);
  void Deflate(const uint8_t* ptr, size_t size);

  std::unique_ptr<PacketWriter> writer_;
  z_stream stream_;

  std::unique_ptr<uint8_t, base::FreeDeleter> buf_;
  uint8_t* const start_;
  uint8_t* const end_;

  bool is_compressing_ = false;
  size_t pending_bytes_ = 0;
};

}  // namespace perfetto

#endif  // SRC_PERFETTO_CMD_PACKET_WRITER_H_
