/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/trace_processor/importers/bugreport/bugreport_parser.h"


#include <string>
#include <unordered_map>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/common/android_log_constants.pbzero.h"
#include "src/trace_processor/forwarding_trace_parser.h"
#include "src/trace_processor/importers/bugreport/dumpsys_parser.h"
#include "src/trace_processor/importers/bugreport/logcat_parser.h"
#include "src/trace_processor/importers/bugreport/analyzers/display_analyzer.h"
#include "src/trace_processor/importers/bugreport/analyzers/performance_analyzer.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/util/gzip_utils.h"
#include "src/trace_processor/util/status_macros.h"



namespace perfetto {
namespace trace_processor {

namespace {

using ResultCode = util::GzipDecompressor::ResultCode;

}  // namespace

BugreportParser::BugreportParser(TraceProcessorContext* context)
    : context_(context) {
  parsers_.emplace_back(new DumpsysParser(context));
  parsers_.emplace_back(new LogcatParser(context));

  analyzers_.emplace_back(new DisplayStateAnalyzer(context));
  analyzers_.emplace_back(new PerformanceAnalyzer(context));
}

BugreportParser::~BugreportParser() = default;

util::Status BugreportParser::Parse(TraceBlobView blob) {
  // TODO: Parse in chunks.
  buffer_.Push(std::move(blob));
  return util::OkStatus();
}

void BugreportParser::NotifyEndOfFile() {
  ParseZip();

  for (const auto& analyzer : analyzers_) {
    analyzer->Analyze();
  }
}

// [local file header 1]
// [encryption header 1]
// [file data 1]
// [data descriptor 1]
// .
// .
// .
// [local file header n]
// [encryption header n]
// [file data n]
// [data descriptor n]
// [archive decryption header]
// [archive extra data record]
// [central directory header 1]
// .
// .
// .
// [central directory header n]
// [zip64 end of central directory record]
// [zip64 end of central directory locator]
// [end of central directory record]

util::Status BugreportParser::ParseZip() {
  while (buffer_.bytes_remaining() >= 4 &&
         buffer_.Peek<uint32_t>() == 0x04034b50) {
    auto header = ParseFileHeader();
    base::Optional<std::vector<uint8_t>> data;
    for (const auto& parser : parsers_) {
      if (parser->CanParse(header.file_name)) {
        if (!data.has_value()) {
          auto raw_bytes = buffer_.ReadBytes(header.compressed_size);
          data = util::GzipDecompressor::DecompressFullyRaw(raw_bytes.data(),
                                                            raw_bytes.size());
        }
        parser->Parse(header.file_name, *data);
      }
    }
    if (!data.has_value()) {
      // If nothing parsed it, just skip it.
      buffer_.Skip(header.compressed_size);
    }
  }
  return util::OkStatus();
}

ZipFileHeader BugreportParser::ParseFileHeader() {
  // local file header signature     4 bytes  (0x04034b50)
  // version needed to extract       2 bytes
  // general purpose bit flag        2 bytes
  // compression method              2 bytes
  // last mod file time              2 bytes
  // last mod file date              2 bytes
  // crc-32                          4 bytes
  // compressed size                 4 bytes
  // uncompressed size               4 bytes
  // file name length                2 bytes
  // extra field length              2 bytes
  buffer_.Read<uint32_t>(); // signature
  ZipFileHeader header;
  header.version = buffer_.Read<uint16_t>();
  header.flags = buffer_.Read<uint16_t>();
  header.compression_method = buffer_.Read<uint16_t>();
  header.last_mod_time = buffer_.Read<uint16_t>();
  header.last_mod_date = buffer_.Read<uint16_t>();
  header.crc32 = buffer_.Read<uint32_t>();
  header.compressed_size = buffer_.Read<uint32_t>();
  header.uncompressed_size = buffer_.Read<uint32_t>();
  auto file_name_length = buffer_.Read<uint16_t>();
  auto extra_field_length = buffer_.Read<uint16_t>();
  header.file_name = buffer_.ReadString(file_name_length);
  header.extra_field = buffer_.ReadBytes(extra_field_length);
  return header;
}

void ByteBuffer::Push(TraceBlobView blob) {
  buffer_.insert(buffer_.end(), blob.data(), blob.data() + blob.size());
}

template<typename T>
T ByteBuffer::Read() {
  T out = Peek<T>();
  bytes_read_ += sizeof(T);
  return out;
}

std::string ByteBuffer::ReadString(size_t size) {
  std::string out(reinterpret_cast<const char*>(data()), size);
  bytes_read_ += size;
  return out;
}

std::vector<uint8_t> ByteBuffer::ReadBytes(size_t size) {
  std::vector<uint8_t> out(data(), data()+size);
  bytes_read_ += size;
  return out;
}

template<typename T>
T ByteBuffer::Peek() {
  T out;
  memcpy(&out, data(), sizeof(T));
  return out;
}

}  // namespace trace_processor
}  // namespace perfetto
