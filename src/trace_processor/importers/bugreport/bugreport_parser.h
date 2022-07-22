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

#pragma once

#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/bugreport/analyzers/bugreport_analyzer.h"
#include "src/trace_processor/importers/bugreport/file_parser.h"
#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/util/gzip_utils.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class ByteBuffer {
 public:
  explicit ByteBuffer() = default;
  
  void Push(TraceBlobView);

  // TODO: Make these safer by doing some sort of bounds checking.
  template<typename T>
  T Read();

  std::string ReadString(size_t size);
  std::vector<uint8_t> ReadBytes(size_t size);

  template<typename T>
  T Peek();

  void Skip(size_t size) { bytes_read_ += size; }

  size_t size() { return buffer_.size(); }
  size_t bytes_remaining() { return size() - bytes_read_; }
  uint8_t* data() { return buffer_.data() + bytes_read_; }

 private:
  std::vector<uint8_t> buffer_;
  size_t bytes_read_ = 0;
};

class ZipFileHeader {
 public:
  uint16_t version;
  uint16_t flags;
  uint16_t compression_method;
  uint16_t last_mod_time;
  uint16_t last_mod_date;
  uint32_t crc32;
  uint32_t compressed_size;
  uint32_t uncompressed_size;
  std::string file_name;
  std::vector<uint8_t> extra_field;
};

class BugreportParser : public ChunkedTraceReader {
 public:
  explicit BugreportParser(TraceProcessorContext*);
  ~BugreportParser() override;

  // ChunkedTraceReader implementation
  util::Status Parse(TraceBlobView) override;
  void NotifyEndOfFile() override;

  util::Status ParseUnowned(const uint8_t*, size_t);
  util::Status ParseZip();
  ZipFileHeader ParseFileHeader();

 private:
  TraceProcessorContext* const context_;
  util::GzipDecompressor decompressor_;
  std::vector<std::unique_ptr<FileParser>> parsers_;
  std::vector<std::unique_ptr<BugreportAnalyzer>> analyzers_;

  ByteBuffer buffer_;
};




}  // namespace trace_processor
}  // namespace perfetto
