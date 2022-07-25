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

#ifndef SRC_TRACE_PROCESSOR_UTIL_ZIP_READER_H_
#define SRC_TRACE_PROCESSOR_UTIL_ZIP_READER_H_

#include <stdint.h>

#include <string>
#include <vector>

#include "perfetto/ext/base/string_view.h"

namespace perfetto {
namespace trace_processor {
namespace util {

class ZipReader;

constexpr size_t kZipFileHdrSize = 30;

class ZipFile {
 public:
  // Note: the lifetime of the lines passed in the vector argument is valid only
  // for the duration of the callback. Don't retain the StringView(s) passed.
  using LinesCallback = std::function<void(std::vector<base::StringView>)>;

  ZipFile();
  ~ZipFile();
  ZipFile(ZipFile&&) noexcept;
  ZipFile& operator=(ZipFile&&) noexcept;
  ZipFile(const ZipFile&) = delete;
  ZipFile& operator=(const ZipFile&) = delete;

  std::vector<uint8_t> Decompress(bool check_crc32 = true) const;
  void DecompressLines(LinesCallback) const;

  const std::string& name() const { return hdr_.name_; }
  uint64_t mtime() const { return hdr_.mtime_; }
  size_t uncompressed_size() const { return hdr_.uncompressed_size_; }
  size_t compressed_size() const { return hdr_.compressed_size_; }

 private:
  friend class ZipReader;

  // This sub-struct is to make the move operators easier to maintain.
  struct Header {
    uint8_t raw_[kZipFileHdrSize]{};
    size_t raw_size_ = 0;
    std::string name_;
    uint64_t mtime_ = 0;
    size_t compressed_size_ = 0;
    size_t uncompressed_size_ = 0;
    size_t name_len_ = 0;
    uint32_t crc32_ = 0;
    uint16_t compression_ = 0;
    bool header_parsed_ = false;
  };

  Header hdr_{};
  std::unique_ptr<uint8_t[]> compressed_data_;
  size_t compressed_data_written_ = 0;
  size_t ignore_bytes_after_fname_ = 0;
  // If adding new fields here, remember to update the move operators.
};

class ZipReader {
 public:
  ZipReader();
  ~ZipReader();

  ZipReader(const ZipReader&) = delete;
  ZipReader& operator=(const ZipReader&) = delete;
  ZipReader(ZipReader&&) = delete;
  ZipReader& operator=(ZipReader&&) = delete;

  void Push(const void* data, size_t len);

  const std::vector<ZipFile>& files() const { return files_; }

 private:
  friend class ZipFile;
  // Returns the number of bytes consumed, up to `len`.
  size_t ParseChunk(const uint8_t* data, size_t len);

  std::vector<ZipFile> files_;
  ZipFile cur_file_;
};

}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_UTIL_ZIP_READER_H_
