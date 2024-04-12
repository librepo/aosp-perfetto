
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

#include "src/trace_processor/importers/perf/chunked_trace_blob_view.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>

#include "perfetto/base/logging.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"

namespace perfetto {
namespace trace_processor {

void ChunkedTraceBlobView::PushBack(TraceBlobView view) {
  if (view.size() == 0) {
    return;
  }
  length_ += view.size();
  data_.push_back(std::move(view));
}

void ChunkedTraceBlobView::PopFront(uint64_t size) {
  PERFETTO_CHECK(size <= length_);
  while (size != 0) {
    if (data_.front().size() <= size) {
      size -= data_.front().size();
      length_ -= data_.front().size();
      data_.pop_front();
    } else {
      data_.front() =
          data_.front().slice_off(size, data_.front().size() - size);
      length_ -= size;
      break;
    }
  }
}

TraceBlobView ChunkedTraceBlobView::FlatSliceOff(size_t offset,
                                                 size_t length) const {
  PERFETTO_CHECK(offset <= length_ && length <= length_ - offset);
  if (length == 0) {
    return TraceBlobView();
  }

  FirstChunk first_chunk = FindOffset(offset);

  if (first_chunk.slice.size() >= length) {
    return first_chunk.slice.slice_off(0, length);
  }

  auto buffer = TraceBlob::Allocate(length);
  ReadImpl(buffer.data(), first_chunk, length);
  return TraceBlobView(std::move(buffer));
}

void ChunkedTraceBlobView::ReadImpl(uint8_t* dest,
                                    const FirstChunk& first_chunk,
                                    size_t size) const {
  if (size == 0) {
    return;
  }

  size_t chunk_size = std::min(size, first_chunk.slice.size());
  memcpy(dest, first_chunk.slice.data(), chunk_size);
  size -= chunk_size;
  dest += chunk_size;

  for (auto it = first_chunk.next; size != 0; ++it) {
    PERFETTO_DCHECK(it != data_.end());
    chunk_size = std::min(size, it->size());
    memcpy(dest, it->data(), chunk_size);
    size -= chunk_size;
    dest += chunk_size;
  }
}

ChunkedTraceBlobView::FirstChunk ChunkedTraceBlobView::FindOffset(
    size_t offset) const {
  if (offset >= length_) {
    return {TraceBlobView(), data_.end()};
  }
  auto it = data_.begin();
  while (offset != 0 && offset >= it->size()) {
    offset -= it->size();
    ++it;
  }
  return {it->slice_off(offset, it->size() - offset), std::next(it)};
}

}  // namespace trace_processor
}  // namespace perfetto
