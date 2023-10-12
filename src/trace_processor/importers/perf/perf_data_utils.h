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

  bool IsFileRangeAvailable(uint64_t start, uint64_t end) {
    return CanAccessFileOffset(start) && CanAccessFileOffset(end);
  }

  template <typename T>
  void Skip() {
    blob_offset_ += sizeof(T);
  }

  template <typename T>
  void ReadOptional(std::optional<T>& obj) {
    obj = ReadFromOffset<T>(blob_offset_);
    blob_offset_ += sizeof(T);
  }

  template <typename T>
  void Read(T& obj) {
    obj = ReadFromOffset<T>(blob_offset_);
    blob_offset_ += sizeof(T);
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

  void SetOffset(uint64_t file_offset) { blob_offset_ = file_offset; }

 private:
  template <typename T>
  T ReadFromOffset(uint64_t file_offset) {
    return *reinterpret_cast<const T*>(blob_->data() + file_offset);
  }

  uint64_t BytesAvailable() {
    return buffer_.size() + blob_->size() - blob_offset_;
  }

  bool CanAccessFileOffset(uint64_t file_offset) {
    return (file_offset >= file_offset_ &&
            file_offset < file_offset_ + BytesAvailable());
  }

  TraceBlobView* blob_ = nullptr;
  std::vector<uint8_t> buffer_ = {};

  // Where we are in relation to the current blob.
  uint64_t blob_offset_ = 0;
  // Where we are in relation to the file.
  uint64_t file_offset_ = 0;
};
}  // namespace perf_utils
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_UTILS_H_
