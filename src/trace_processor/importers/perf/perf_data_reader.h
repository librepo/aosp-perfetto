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

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

class Reader {
 public:
  Reader() = default;
  explicit Reader(TraceBlobView first_blob) : tbv_(std::move(first_blob)) {}

  void Append(TraceBlobView blob) {
    uint64_t size_before = BytesAvailable();
    buffer_.insert(buffer_.end(), tbv_.data() + blob_offset_,
                   tbv_.data() + tbv_.size());
    tbv_ = std::move(blob);
    blob_offset_ = 0;

    // Post condition.
    PERFETTO_CHECK(BytesAvailable() == size_before + blob.size());
  }

  template <typename T>
  void ReadOptional(std::optional<T>& obj) {
    T val;
    Read(val);
    obj = val;
  }

  template <typename T>
  void Read(T& obj) {
    Peek(obj);
    Skip<T>();
  }

  template <typename T>
  void Skip() {
    uint64_t bytes_available_before = BytesAvailable();
    uint64_t bytes_to_skip = sizeof(T);
    PERFETTO_CHECK(CanReadSize(bytes_to_skip));

    // Incrementing file offset is not related to the way data is split.
    file_offset_ += bytes_to_skip;
    uint64_t bytes_in_buffer = BytesInBuffer();

    // Empty buffer. Increment |blob_offset_|.
    if (bytes_in_buffer == 0) {
      buffer_offset_ = 0;
      buffer_.clear();
      blob_offset_ += bytes_to_skip;
      PERFETTO_CHECK(BytesAvailable() == bytes_available_before - sizeof(T));
      return;
    }

    // Size fits in buffer.
    if (bytes_in_buffer >= bytes_to_skip) {
      buffer_offset_ += bytes_to_skip;
      PERFETTO_CHECK(BytesAvailable() == bytes_available_before - sizeof(T));
      return;
    }

    PERFETTO_FATAL("Needs to be rewritten");

    // Empty the buffer and increase the |blob_offset_|.
    buffer_offset_ = 0;
    buffer_.clear();
    blob_offset_ += bytes_to_skip - bytes_in_buffer;
    PERFETTO_CHECK(BytesAvailable() == bytes_available_before - sizeof(T));
  }

  template <typename T>
  void Peek(T& obj) {
    uint64_t bytes_available_before = BytesAvailable();
    constexpr uint64_t peek_size = sizeof(T);
    PERFETTO_CHECK(CanReadSize(peek_size));

    // Read if there is no buffer.
    if (BytesInBuffer() == 0) {
      obj = PeekInBlob<T>();
      PERFETTO_CHECK(BytesAvailable() == bytes_available_before);
      return;
    }

    if (BytesInBuffer() >= peek_size) {
      obj = PeekInBuffer<T>();
      PERFETTO_CHECK(BytesAvailable() == bytes_available_before);
      return;
    }

    PERFETTO_FATAL("Needs to be rewritten");

    // If the object is between buffer and blob we have to first move the front
    // of the blob to the buffer.
    obj = PeekBetweenBufferAndBlob<T>();
    PERFETTO_CHECK(BytesAvailable() == bytes_available_before);
  }

  TraceBlobView GetTraceBlobView(uint64_t data_size) {
    PERFETTO_CHECK(CanReadSize(data_size));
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

  template <typename T>
  std::vector<T> ReadVector(uint64_t size) {
    PERFETTO_CHECK(CanReadSize(sizeof(T) * size));
    std::vector<T> res;
    res.resize(size);
    for (uint32_t i = 0; i < size; i++) {
      Read(res[i]);
    }
    return res;
  }

  bool CanAccessFileRange(uint64_t start, uint64_t end) {
    return CanAccessFileOffset(start) && CanAccessFileOffset(end);
  }

  bool CanReadSize(uint64_t size) { return size <= BytesAvailable(); }

  void SetNewFileOffset(uint64_t new_file_offset) {
    PERFETTO_CHECK(new_file_offset >= file_offset_);
    SkipInternal(new_file_offset - file_offset_);
  }

  uint64_t current_file_offset() const { return file_offset_; }

 private:
  template <typename T>
  T PeekInBlob() {
    T val;
    memcpy(&val, tbv_.data() + blob_offset_, sizeof(T));
    return val;
  }

  template <typename T>
  T PeekInBuffer() {
    PERFETTO_CHECK(buffer_offset_ + sizeof(T) <= buffer_.size());
    T val;
    memcpy(&val, buffer_.data() + buffer_offset_, sizeof(T));
    return val;
  }

  template <typename T>
  T PeekBetweenBufferAndBlob() {
    // When data is in between two modes, we need to transfer required bytes
    // into the buffer and update the |blob_offset_| to account for removed
    // bytes.
    uint64_t bytes_from_blob = sizeof(T) - BytesInBuffer();
    buffer_.insert(buffer_.end(), tbv_.data() + blob_offset_,
                   tbv_.data() + blob_offset_ + bytes_from_blob);
    blob_offset_ += bytes_from_blob;

    PERFETTO_CHECK(buffer_.size() == sizeof(T));
    return PeekInBuffer<T>();
  }

  void SkipInternal(uint64_t bytes_to_skip) {
    PERFETTO_CHECK(CanReadSize(bytes_to_skip));

    // Incrementing file offset is not related to the way data is split.
    file_offset_ += bytes_to_skip;
    uint64_t bytes_in_buffer = BytesInBuffer();

    // Empty buffer. Increment |blob_offset_|.
    if (bytes_in_buffer == 0) {
      buffer_offset_ = 0;
      buffer_.clear();
      blob_offset_ += bytes_to_skip;
      return;
    }

    // Size fits in buffer.
    if (bytes_in_buffer <= bytes_to_skip) {
      buffer_offset_ += bytes_to_skip;
      return;
    }

    // Empty the buffer and increase the |blob_offset_|.
    buffer_offset_ = 0;
    buffer_.clear();
    blob_offset_ += bytes_to_skip - bytes_in_buffer;
  }

  uint64_t BytesInBuffer() const {
    PERFETTO_CHECK(buffer_.size() >= buffer_offset_);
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
