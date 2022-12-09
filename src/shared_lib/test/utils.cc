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

#include "src/shared_lib/test/utils.h"

#include "perfetto/public/abi/heap_buffer.h"
#include "perfetto/public/pb_msg.h"
#include "perfetto/public/pb_utils.h"

namespace perfetto {
namespace shlib {
namespace test_utils {
namespace {

std::string ToHexChars(uint8_t val) {
  std::string ret;
  uint8_t high_nibble = (val & 0xF0) >> 4;
  uint8_t low_nibble = (val & 0xF);
  static const char hex_chars[] = "0123456789ABCDEF";
  ret.push_back(hex_chars[high_nibble]);
  ret.push_back(hex_chars[low_nibble]);
  return ret;
}

}  // namespace

TracingSession TracingSession::Builder::Build() {
  struct PerfettoPbMsgWriter writer;
  struct PerfettoHeapBuffer* hb = PerfettoHeapBufferCreate(&writer.writer);

  struct PerfettoPbMsg cfg;
  PerfettoPbMsgInit(&cfg, &writer);

  {
    struct PerfettoPbMsg buffers;
    PerfettoPbMsgBeginNested(&cfg, &buffers, 1 /*buffers*/);

    PerfettoPbMsgAppendType0Field(&buffers, 1 /*size_kb*/, 1024);

    PerfettoPbMsgEndNested(&cfg);
  }

  {
    struct PerfettoPbMsg data_sources;
    PerfettoPbMsgBeginNested(&cfg, &data_sources, 2 /*data_sources*/);

    {
      struct PerfettoPbMsg ds_cfg;
      PerfettoPbMsgBeginNested(&data_sources, &ds_cfg, 1 /*config*/);

      PerfettoPbMsgAppendCStrField(&ds_cfg, 1 /*name*/,
                                   data_source_name_.c_str());

      PerfettoPbMsgEndNested(&data_sources);
    }

    PerfettoPbMsgEndNested(&cfg);
  }
  size_t cfg_size = PerfettoStreamWriterWritten(&writer.writer);
  std::unique_ptr<uint8_t[]> ser(new uint8_t[cfg_size]);
  PerfettoHeapBufferCopyContent(hb, &writer.writer, ser.get(), cfg_size);
  PerfettoHeapBufferDestroy(hb, &writer.writer);

  struct PerfettoTracingSessionImpl* ts =
      PerfettoTracingSessionImplCreate(PERFETTO_BACKEND_IN_PROCESS);

  PerfettoTracingSessionImplSetup(ts, ser.get(), cfg_size);

  PerfettoTracingSessionImplStartBlocking(ts);

  TracingSession ret;
  ret.session_ = ts;
  return ret;
}

TracingSession::TracingSession(TracingSession&& other) noexcept {
  session_ = other.session_;
  other.session_ = nullptr;
}

TracingSession::~TracingSession() {
  if (!session_) {
    return;
  }
  if (!stopped_) {
    PerfettoTracingSessionImplStopBlocking(session_);
  }
  PerfettoTracingSessionImplDelete(session_);
}

void TracingSession::StopBlocking() {
  stopped_ = true;
  PerfettoTracingSessionImplStopBlocking(session_);
}

std::vector<uint8_t> TracingSession::ReadBlocking() {
  std::vector<uint8_t> data;
  PerfettoTracingSessionImplReadTraceBlocking(
      session_,
      [](struct PerfettoTracingSessionImpl*, const void* trace_data,
         size_t size, bool, void* user_arg) {
        std::vector<uint8_t>& dst =
            *static_cast<std::vector<uint8_t>*>(user_arg);
        auto* src = static_cast<const uint8_t*>(trace_data);
        dst.insert(dst.end(), src, src + size);
      },
      &data);
  return data;
}

}  // namespace test_utils
}  // namespace shlib
}  // namespace perfetto

std::ostream& operator<<(std::ostream& os,
                         const PerfettoPbDecoderField& field) {
  PerfettoPbDecoderStatus status =
      static_cast<PerfettoPbDecoderStatus>(field.status);
  switch (status) {
    case PERFETTO_PB_DECODER_ERROR:
      os << "MALFORMED PROTOBUF";
      break;
    case PERFETTO_PB_DECODER_DONE:
      os << "DECODER DONE";
      break;
    case PERFETTO_PB_DECODER_OK:
      switch (field.wire_type) {
        case PERFETTO_PB_WIRE_TYPE_DELIMITED:
          os << "\"";
          for (size_t i = 0; i < field.value.delimited.len; i++) {
            os << perfetto::shlib::test_utils::ToHexChars(
                      field.value.delimited.start[i])
               << " ";
          }
          os << "\"";
          break;
        case PERFETTO_PB_WIRE_TYPE_VARINT:
          os << "varint: " << field.value.integer64;
          break;
        case PERFETTO_PB_WIRE_TYPE_FIXED32:
          os << "fixed32: " << field.value.integer32;
          break;
        case PERFETTO_PB_WIRE_TYPE_FIXED64:
          os << "fixed64: " << field.value.integer64;
          break;
      }
      break;
  }
  return os;
}
