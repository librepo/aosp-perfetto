/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_FILE_BUFFER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_FILE_BUFFER_H_

#include <stdint.h>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/chunked_trace_blob_view.h"
#include "src/trace_processor/importers/perf/perf_file.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

// Wrapper around a ChunkedTraceBlobView that keeps track of the position in the
// perf file. It also provides convenience methods to access data in a given
// section.
// As you read data from a perf file you can append it. Then use
// `FlatSliceSection` to obtain contiguous chunks of memory to perform reads and
// finally use `PopFront` to free space in the buffer once tha data is no longer
// needed.
class PerfFileBuffer {
 public:
  PerfFileBuffer() = default;

  // Appends data to the buffer.
  void Append(TraceBlobView tbv) { buffer_.PushBack(std::move(tbv)); }

  // Check whether the buffer contains all the data for the given section.
  // Note that if the start of the section is before the file_offset() it will
  // be impossible to ever see that data again (we can only append).
  bool HasDataForSection(const PerfFile::Section& section) const {
    return section.offset >= file_offset_ && section.end() <= end();
  }

  //
  TraceBlobView FlatSliceSection(const PerfFile::Section& section) const {
    PERFETTO_CHECK(section.offset >= file_offset_);
    return buffer_.FlatSliceOff(section.offset - file_offset_, section.size);
  }

  // Shrinks the buffer by the given amount by dropping bytes from the front of
  // the buffer. This increases the file_offset by that same amount.
  void PopFront(uint64_t bytes) {
    buffer_.PopFront(bytes);
    file_offset_ += bytes;
  }

  // Byte location in the perf file of the first byte available in the buffer.
  size_t file_offset() const { return file_offset_; }

  // Total amount of data available in the buffer.
  size_t size() const { return buffer_.size(); }

 private:
  size_t end() const { return buffer_.size() + file_offset_; }

  ChunkedTraceBlobView buffer_;

  // Where we are in relation to the file.
  size_t file_offset_ = 0;
};

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_FILE_BUFFER_H_
