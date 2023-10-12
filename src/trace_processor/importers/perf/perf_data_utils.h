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
  Reader(const TraceBlobView& blob,
         const std::vector<uint8_t>& buffer,
         uint64_t start_offset_into_file)
      : blob_(blob),
        buffer_(buffer),
        cur_offset_into_file_(start_offset_into_file) {
    base::ignore_result(buffer_);
  }

  explicit Reader(const TraceBlobView& blob) : Reader(blob, {}, 0) {}

  template <typename T>
  T ReadFromOffset(uint64_t file_offset) {
    return *reinterpret_cast<const T*>(blob_.data() + file_offset -
                                       cur_offset_into_file_);
  }

  template <typename T>
  void Skip() {
    current_file_offset_ += sizeof(T);
  }

  template <typename T>
  void ReadOptional(std::optional<T>& obj) {
    obj = ReadFromOffset<T>(current_file_offset_);
    current_file_offset_ += sizeof(T);
  }

  template <typename T>
  void Read(T& obj) {
    obj = ReadFromOffset<T>(current_file_offset_);
    current_file_offset_ += sizeof(T);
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

  void set_offset(uint64_t file_offset) { current_file_offset_ = file_offset; }

 private:
  const TraceBlobView& blob_;
  const std::vector<uint8_t>& buffer_;
  uint64_t cur_offset_into_file_;
  uint64_t current_file_offset_ = 0;
};
}  // namespace perf_utils
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_UTILS_H_
