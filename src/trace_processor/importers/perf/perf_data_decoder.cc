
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

#include "src/trace_processor/importers/perf/perf_data_decoder.h"
#include "local_perf_event.h"

#include <cinttypes>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>

#include "perfetto/base/logging.h"
#include "perfetto/protozero/field.h"
#include "src/trace_processor/importers/perf/file_header.h"

namespace perfetto {
namespace trace_processor {
namespace {
template <class T>
void ZeroInitialize(T& dest) {
  static_assert(std::has_unique_object_representations_v<T>);
  memset(&dest, 0, sizeof(T));
}
}  // namespace

bool PerfDataDecoder::Read(void* dest, size_t size) {
  if (size > bytes_left()) {
    return false;
  }

  memcpy(dest, current_, size);
  current_ += size;
  return true;
}

bool PerfDataDecoder::ReadCString(std::string& out) {
  const char* str = reinterpret_cast<const char*>(current_);
  size_t len = 0;

  while (true) {
    if (len == bytes_left()) {
      return false;
    }
    if (str[len] == '\0') {
      break;
    }
    ++len;
  }

  current_ += len + 1;
  out = std::string(str, len);
  return true;
}

bool PerfDataDecoder::ReadSection(perf_file::Section& section) {
  return ReadInteger(section.offset) && ReadInteger(section.size);
}

bool PerfDataDecoder::ReadBytes(size_t size, ::protozero::ConstBytes& bytes) {
  if (bytes_left() < size) {
    return false;
  }
  bytes.data = current_;
  bytes.size = size;
  current_ += size;
  return true;
}

bool PerfDataDecoder::Advance(size_t size) {
  if (bytes_left() < size) {
    return false;
  }
  current_ += size;
  return true;
}

bool PerfDataDecoder::ReadRecord(PerfRecordData& data) {
  static_assert(
      std::has_unique_object_representations_v<decltype(data.header)>);
  constexpr size_t kHeaderSize = sizeof(data.header);
  return ReadPerfEventHeader(data.header) && data.header.size >= kHeaderSize &&
         ReadBytes(data.header.size - kHeaderSize, data.payload);
}

bool PerfDataDecoder::ReadChars(size_t size, ::protozero::ConstChars& chars) {
  ::protozero::ConstBytes bytes;
  if (!ReadBytes(size, bytes)) {
    return false;
  }
  chars.data = reinterpret_cast<const char*>(bytes.data);
  chars.size = bytes.size;
  return true;
}

bool PerfDataDecoder::ReadPerfEventHeader(perf_event_header& header) {
  static_assert(std::has_unique_object_representations_v<perf_event_header>);
  // TODO(carlscab):Need to take care of endianess.
  return Read(&header, sizeof(perf_event_header));
}

bool PerfDataDecoder::ReadPerfEventAttr(perf_event_attr& attr,
                                        size_t attr_size) {
  static_assert(std::has_unique_object_representations_v<perf_event_attr>);
  if (bytes_left() < attr_size) {
    return false;
  }
  // TODO(carlscab): Need to take care of endianess.

  const size_t attr_bytes_to_read =
      std::min(attr_size, sizeof(perf_event_attr));
  const size_t attr_bytes_to_skip = attr_size - attr_bytes_to_read;

  ZeroInitialize(attr);
  PERFETTO_CHECK(Read(&attr, attr_bytes_to_read));

  current_ += attr_bytes_to_skip;
  return true;
}

void PerfDataDecoder::ConsumeAll(std::vector<uint8_t>& dest) {
  dest.insert(dest.end(), current_, end());
  current_ = end();
}

bool PerfDataDecoder::AppendBytes(size_t size, std::vector<uint8_t>& out) {
  if (bytes_left() < size) {
    return false;
  }
  out.insert(out.end(), current_, current_ + size);
  current_ += size;
  return true;
}

bool PerfDataDecoder::ReadString(std::string& out) {
  uint32_t len;
  ::protozero::ConstChars chars;
  if (!ReadInteger(len) || len == 0 || !ReadChars(len, chars)) {
    return false;
  }

  if (chars.data[len - 1] != '\0') {
    PERFETTO_ELOG("String was not null terminated.");
    return false;
  }

  out = std::string(chars.data, len - 1);
  return true;
}

}  // namespace trace_processor
}  // namespace perfetto
