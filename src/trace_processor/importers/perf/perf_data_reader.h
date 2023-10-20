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
#include <cstring>
#include <optional>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

// Reader class for tokenizing and parsing. Currently used by perf importer, but
// it's design is not related to perf. Responsible for hiding away the
// complexity of reading values from TraceBlobView and glueing the tbvs together
// in case there is data between many of them.
class Reader {
 public:
  Reader() = default;
  explicit Reader(TraceBlobView tbv) : tbv_(std::move(tbv)) {}

  // Updates old TraceBlobView with new one. If there is data left in the old
  // one, it will be saved in the buffer.
  void Append(TraceBlobView tbv) {
    uint64_t size_before = BytesAvailable();
    buffer_.insert(buffer_.end(), tbv_.data() + blob_offset_,
                   tbv_.data() + tbv_.size());
    tbv_ = std::move(tbv);
    blob_offset_ = 0;

    // Post condition. Checks whether no data has been lost in the Append.
    PERFETTO_DCHECK(BytesAvailable() == size_before + tbv.size());
  }

  // Reads the |obj| and updates |file_offset_| of the reader.
  // NOTE: Assumes count of bytes available is higher than sizeof(T).
  template <typename T>
  void Read(T& obj) {
    Peek(obj);
    Skip<T>();
  }

  // Reads the T value for std::optional<T>.
  // NOTE: Assumes count of bytes available is higher than sizeof(T).
  template <typename T>
  void ReadOptional(std::optional<T>& obj) {
    T val;
    Read(val);
    obj = val;
  }

  // Reads all of the data in the |vec| and updates |file_offset_| of the
  // reader.
  // NOTE: Assumes count of bytes available is higher than sizeof(T).
  template <typename T>
  void ReadVector(std::vector<T>& vec) {
    PERFETTO_DCHECK(CanReadSize(sizeof(T) * vec.size()));
    for (T& val : vec) {
      Read(val);
    }
  }

  // Updates the |file_offset_| by the sizeof(T).
  // NOTE: Assumes count of bytes available is higher than sizeof(T).
  template <typename T>
  void Skip() {
    SkipInternal(sizeof(T));
  }

  // Peeks the |obj| without updating the |file_offset_| of the reader.
  // NOTE: Assumes count of bytes available is higher than sizeof(T).
  template <typename T>
  void Peek(T& obj) const {
    PERFETTO_DCHECK(CanReadSize(sizeof(T)));

    uint64_t bytes_available_before = BytesAvailable();
    uint64_t bytes_in_buffer = BytesInBuffer();

    // Read from blob.
    if (PERFETTO_LIKELY(bytes_in_buffer == 0)) {
      PeekInBlob(obj);
      PERFETTO_DCHECK(BytesAvailable() == bytes_available_before);
      return;
    }

    // Read from buffer.
    if (bytes_in_buffer >= sizeof(T)) {
      PeekInBuffer(obj);
      PERFETTO_DCHECK(BytesAvailable() == bytes_available_before);
      return;
    }

    // Read from blob and buffer.
    uint64_t bytes_from_blob = sizeof(T) - bytes_in_buffer;

    std::vector<uint8_t> tmp_buffer;
    tmp_buffer.reserve(sizeof(T));
    tmp_buffer.insert(tmp_buffer.end(), buffer_.data() + buffer_offset_,
                      buffer_.data() + buffer_.size());
    tmp_buffer.insert(tmp_buffer.end(), tbv_.data() + blob_offset_,
                      tbv_.data() + bytes_from_blob);

    memcpy(&obj, tmp_buffer.data(), sizeof(T));
    PERFETTO_DCHECK(BytesAvailable() == bytes_available_before);
  }

  // Creates TraceBlobView with data of |data_size| bytes from current offset.
  // NOTE: Assumes count of bytes available is higher than sizeof(T).
  TraceBlobView GetTraceBlobView(uint64_t data_size) const {
    PERFETTO_DCHECK(CanReadSize(data_size));
    uint64_t bytes_in_buffer = BytesInBuffer();

    if (bytes_in_buffer == 0) {
      return tbv_.slice(tbv_.data() + blob_offset_, data_size);
    }

    auto blob = TraceBlob::Allocate(data_size);

    if (bytes_in_buffer >= data_size) {
      memcpy(blob.data(), buffer_.data() + buffer_offset_, data_size);
      return TraceBlobView(std::move(blob));
    }

    uint64_t bytes_from_blob = data_size - bytes_in_buffer;
    memcpy(blob.data(), buffer_.data() + buffer_offset_, bytes_in_buffer);
    memcpy(blob.data() + bytes_in_buffer, tbv_.data() + blob_offset_,
           bytes_from_blob);
    return TraceBlobView(std::move(blob));
  }

  // Returns if there is enough data to read offsets between |start| and |end|.
  bool CanAccessFileRange(uint64_t start, uint64_t end) const {
    return CanAccessFileOffset(start) && CanAccessFileOffset(end);
  }

  // Returns if there is enough data to read |size| bytes.
  bool CanReadSize(uint64_t size) const { return size <= BytesAvailable(); }

  // Moves |file_offset_| of reader to the |new_file_offset|, which has to be
  // higher than the previous value.
  // NOTE: Assumes enough data available to move to the new offset.
  void SetNewFileOffset(uint64_t new_file_offset) {
    PERFETTO_DCHECK(new_file_offset >= file_offset_);
    SkipInternal(new_file_offset - file_offset_);
  }

  uint64_t current_file_offset() const { return file_offset_; }

 private:
  template <typename T>
  void PeekInBlob(T& val) const {
    memcpy(&val, tbv_.data() + blob_offset_, sizeof(T));
  }

  template <typename T>
  void PeekInBuffer(T& val) const {
    PERFETTO_DCHECK(buffer_offset_ + sizeof(T) <= buffer_.size());
    memcpy(&val, buffer_.data() + buffer_offset_, sizeof(T));
  }

  void SkipInternal(uint64_t bytes_to_skip) {
    uint64_t bytes_available_before = BytesAvailable();
    PERFETTO_DCHECK(CanReadSize(bytes_to_skip));

    // Incrementing file offset is not related to the way data is split.
    file_offset_ += bytes_to_skip;
    uint64_t bytes_in_buffer = BytesInBuffer();

    // Empty buffer. Increment |blob_offset_|.
    if (bytes_in_buffer == 0) {
      buffer_offset_ = 0;
      buffer_.clear();
      blob_offset_ += bytes_to_skip;
      PERFETTO_DCHECK(BytesAvailable() ==
                      bytes_available_before - bytes_to_skip);
      return;
    }

    // Size fits in buffer.
    if (bytes_in_buffer >= bytes_to_skip) {
      buffer_offset_ += bytes_to_skip;
      PERFETTO_DCHECK(BytesAvailable() ==
                      bytes_available_before - bytes_to_skip);
      return;
    }

    // Empty the buffer and increase the |blob_offset_|.
    buffer_offset_ = 0;
    buffer_.clear();
    blob_offset_ += bytes_to_skip - bytes_in_buffer;
    PERFETTO_DCHECK(BytesAvailable() == bytes_available_before - bytes_to_skip);
  }

  uint64_t BytesInBuffer() const {
    PERFETTO_DCHECK(buffer_.size() >= buffer_offset_);
    return buffer_.size() - buffer_offset_;
  }
  uint64_t BytesInBlob() const { return tbv_.size() - blob_offset_; }
  uint64_t BytesAvailable() const { return BytesInBuffer() + BytesInBlob(); }

  bool CanAccessFileOffset(uint64_t off) const {
    return off >= file_offset_ && off <= file_offset_ + BytesAvailable();
  }

  TraceBlobView tbv_;
  std::vector<uint8_t> buffer_ = {};

  // Where we are in relation to the current blob.
  uint64_t blob_offset_ = 0;
  // Where we are in relation to the file.
  uint64_t file_offset_ = 0;
  // Where we are in relation to the buffer.
  uint64_t buffer_offset_ = 0;
};
}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_READER_H_
