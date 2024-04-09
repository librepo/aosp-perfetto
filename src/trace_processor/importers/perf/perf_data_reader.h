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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_READER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_READER_H_

#include <stdint.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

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

// Helper to read various types of data fields contained in a perf file.
// All methods return a boolean indicating whether the read was successful. A
// false value means there was not enough data in the underlying buffer to
// satisfy the read.
class Reader {
 public:
  explicit Reader(TraceBlobView tbv)
      : buffer_(tbv.blob()),
        current_(tbv.data()),
        end_(current_ + tbv.size()) {}

  // Data left to be read. The value returned here decrements as read or skip
  // methods are called.
  size_t size_left() const { return static_cast<size_t>(end_ - current_); }

  template <typename T>
  bool Read(T& obj) {
    static_assert(std::has_unique_object_representations_v<T>);
    return Read(&obj, sizeof(T));
  }

  bool Read(void* dest, size_t size) {
    if (size_left() < size) {
      return false;
    }
    memcpy(dest, current_, size);
    current_ += size;
    return true;
  }

  bool Skip(size_t size) {
    if (size_left() < size) {
      return false;
    }
    current_ += size;
    return true;
  }

  template <typename T>
  bool Skip() {
    return Skip(sizeof(T));
  }

  // Reads consecutive values and stores them in the given vector. Reads as many
  // entries as the current vector size.
  template <typename T>
  bool ReadVector(std::vector<T>& vec) {
    static_assert(std::has_unique_object_representations_v<T>);
    size_t size = sizeof(T) * vec.size();
    if (size_left() < size) {
      return false;
    }
    memcpy(vec.data(), current_, size);
    current_ += size;
    return true;
  }

  // Convenience helper for reading values and storing them in an optional<>
  // wrapper.
  template <typename T>
  bool ReadOptional(std::optional<T>& obj) {
    T val;
    if (!Read(val)) {
      return false;
    }
    obj = val;
    return true;
  }

  // Reads a null terminated string.
  bool ReadCString(std::string& out) {
    for (const uint8_t* ptr = current_; ptr != end_; ++ptr) {
      if (*ptr == 0) {
        out = std::string(reinterpret_cast<const char*>(current_),
                          static_cast<size_t>(ptr - current_));
        current_ = ptr;
        return true;
      }
    }

    return false;
  }

 private:
  RefPtr<TraceBlob> buffer_;
  const uint8_t* current_;
  const uint8_t* end_;
};

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_READER_H_
