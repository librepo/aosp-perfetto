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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_CHUNKED_TRACE_BLOB_VIEW_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_CHUNKED_TRACE_BLOB_VIEW_H_

#include <cstddef>
#include <cstdint>

#include "perfetto/ext/base/circular_queue.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto::trace_processor::perf_importer {

// Helper class that keeps a collection of `TraceBlobView' instances stored in a
// queue and provides an interface to access the data as if the memory regions
// were contiguous. Trace files might be read in chunks of arbitrary size and
// this class abstracts that away and gives a contiguous view of memory.
class ChunkedTraceBlobView {
 public:
  // Trivial empty ctor.
  ChunkedTraceBlobView() : length_(0) {}

  ~ChunkedTraceBlobView() = default;

  ChunkedTraceBlobView(ChunkedTraceBlobView&& other) = default;
  ChunkedTraceBlobView& operator=(ChunkedTraceBlobView&& other) noexcept =
      default;

  ChunkedTraceBlobView(const ChunkedTraceBlobView&) = delete;
  ChunkedTraceBlobView& operator=(const ChunkedTraceBlobView&) = delete;

  // Current length. This is the sum of the lengths of all `TraceBlobView` still
  // present.
  uint64_t length() const { return length_; }

  // Adds a `TraceBlobView` at the back.
  void PushBack(TraceBlobView view);
  // Pops the amount of data from the front. This will reduce the size returned
  // by `length()`.
  void PopFrontBytes(uint64_t size);

  // Similar to `TraceBlobView::slice_off`, creates a slice with data starting
  // at `offset`and of the given `length`. This method might need to allocate a
  // new buffer and copy data into it (if the requested data spans multiple
  // TraceBlobView instances).
  // `offset` + `length` must be <= `length()`.
  TraceBlobView FlatSliceOff(size_t offset, size_t length) const;

 private:
  struct FirstChunk {
    TraceBlobView slice;
    base::CircularQueue<TraceBlobView>::Iterator next;
  };
  // Finds the `TraceBlobView` at `offset` and returns a slice starting at that
  // offset and spanning the rest of the `TraceBlobView`. It also returns an
  // iterator to the next `TraceBlobView` instance (which might be `end()`).
  FirstChunk FindAtOffset(size_t offset) const;

  // Reads `size` bytes starting at `first_chunk` and writes them  into `dest`.
  void ReadImpl(uint8_t* dest,
                const FirstChunk& first_chunk,
                size_t size) const;

  // CircularQueue has no const_iterator, so mutable is needed to access it from
  // const methods.
  mutable base::CircularQueue<TraceBlobView> data_;
  uint64_t length_{0};
};

}  // namespace perfetto::trace_processor::perf_importer

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_CHUNKED_TRACE_BLOB_VIEW_H_
