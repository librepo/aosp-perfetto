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

#include <string>
#include <vector>

#include "perfetto/ext/base/paged_memory.h"
#include "perfetto/ext/base/string_view.h"

namespace perfetto {
namespace trace_processor {
namespace util {

class ZipReader;

class ZipFile {
 public:
  enum Compression { kNoCompression = 0, kDeflate = 8, kUnsupported = -1 };
  explicit ZipFile(const ZipReader* zr) : zr_(zr) {}
  ~ZipFile();
  ZipFile(ZipFile&) noexcept;
  ZipFile(const ZipFile&);

  std::vector<uint8_t> Decompress() const;
  void DecompressLines(std::function<void(std::vector<base::StringView>)>) const;


  const std::string& name() const { return name_; }
  const uint8_t* data() const;
  uint64_t mtime() const { return mtime_; }
  size_t uncompressed_size() const { return uncompressed_size_; }
  size_t compressed_size() const { return compressed_size_; }
  Compression compression() const { return compression_; }

 private:
  friend class ZipReader;
  const ZipReader* zr_;
  std::string name_;
  Compression compression_ = kUnsupported;
  uint64_t mtime_ = 0;
  size_t off_ = 0;
  size_t uncompressed_size_ = 0;
  size_t compressed_size_ = 0;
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
  bool ParseIncrementally();

  base::PagedMemory buf_;
  size_t buf_used_ = 0;
  size_t bytes_parsed_ = 0;
  std::vector<ZipFile> files_;
};

}  // namespace util
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_UTIL_ZIP_READER_H_
