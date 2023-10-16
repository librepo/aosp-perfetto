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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_UTILS_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_UTILS_H_

#include <stdint.h>
#include <optional>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto {
namespace trace_processor {
namespace perf_utils {

using TraceBlobView = perfetto::trace_processor::TraceBlobView;

class Reader {
 public:
  Reader() = default;
  explicit Reader(TraceBlobView* first_blob) : blob_(first_blob) {}

  void UpdateBlob(TraceBlobView* blob) {
    // If there is data left in the old blob, put it into the |buffer_|.
    if (blob_ && blob_offset_ != (blob_->size() - 1)) {
      buffer_.insert(buffer_.end(), blob_->data() + blob_offset_,
                     blob_->data() + blob_->size());
    }

    blob_ = blob;
    blob_offset_ = 0;
  }

  bool CanAccessFileRange(uint64_t start, uint64_t end) {
    return CanAccessFileOffset(start) && CanAccessFileOffset(end);
  }

  bool CanReadSize(uint64_t size) {
    return CanAccessFileOffset(current_file_offset() + size);
  }

  template <typename T>
  void Skip() {
    SkipInternal(sizeof(T));
  }

  template <typename T>
  void ReadOptional(std::optional<T>& obj) {
    obj = ReadInternal<T>();
  }

  template <typename T>
  void Read(T& obj) {
    obj = ReadInternal<T>();
  }

  template <typename T>
  std::vector<T> ReadVector(uint64_t size) {
    std::vector<T> res;
    res.resize(size);
    for (uint32_t i = 0; i < size; i++) {
      Read(res[i]);
    }
    return res;
  }

  void SetNewFileOffset(uint64_t new_file_offset) {
    PERFETTO_DCHECK(new_file_offset >= file_offset_);
    SkipInternal(new_file_offset - file_offset_);
  }

  uint64_t current_file_offset() const { return file_offset_; }

 private:
  // Assumes there are enough bytes to read the value.
  template <typename T>
  T ReadInternal() {
    constexpr uint64_t read_size = sizeof(T);
    file_offset_ += read_size;

    // Read if there is no buffer.
    if (buffer_.empty()) {
      T obj = *reinterpret_cast<const T*>(blob_->data() + blob_offset_);
      blob_offset_ += read_size;
      return obj;
    }

    // Read if |read_size| fits in buffer.
    if (buffer_.size() - buffer_offset_ > read_size) {
      T obj = *reinterpret_cast<const T*>(buffer_.data() + buffer_offset_);
      buffer_offset_ += read_size;
      if (buffer_offset_ >= buffer_.size()) {
        buffer_ = {};
        buffer_offset_ = 0;
      }
      return obj;
    }

    // Read if |read_size| spills out of the buffer.
    uint64_t bytes_from_blob = read_size - (buffer_.size() - buffer_offset_);
    buffer_.insert(buffer_.end(), blob_->data() + blob_offset_,
                   blob_->data() + blob_offset_ + bytes_from_blob);
    PERFETTO_CHECK(buffer_.size() == read_size);

    T obj = *reinterpret_cast<const T*>(buffer_.data() + buffer_offset_);
    buffer_ = {};
    buffer_offset_ = 0;
    blob_offset_ += bytes_from_blob;
    return obj;
  }

  void SkipInternal(uint64_t bytes_to_skip) {
    file_offset_ += bytes_to_skip;

    // Empty buffer. Increment |blob_offset_|.
    if (buffer_.empty()) {
      blob_offset_ += bytes_to_skip;
      return;
    }

    buffer_offset_ += bytes_to_skip;
    int64_t blob_bytes_to_skip = static_cast<int64_t>(buffer_.size()) -
                                 static_cast<int64_t>(buffer_offset_);
    if (blob_bytes_to_skip > 0) {
      return;
    }
    buffer_ = {};
    buffer_offset_ = 0;
    blob_offset_ += static_cast<uint64_t>(-blob_bytes_to_skip);
  }

  uint64_t BytesAvailable() const {
    return buffer_.size() + blob_->size() - blob_offset_;
  }

  bool CanAccessFileOffset(uint64_t off) const {
    return off >= file_offset_ && off < file_offset_ + BytesAvailable();
  }

  TraceBlobView* blob_ = nullptr;
  std::vector<uint8_t> buffer_ = {};

  // Where we are in relation to the current blob.
  uint64_t blob_offset_ = 0;
  // Where we are in relation to the file.
  uint64_t file_offset_ = 0;
  // Where we are in relation to the buffer.
  uint64_t buffer_offset_ = 0;
};
}  // namespace perf_utils
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_UTILS_H_
