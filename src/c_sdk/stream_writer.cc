/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "perfetto/c_sdk/stream_writer.h"

#include <algorithm>

#include "perfetto/base/compiler.h"
#include "perfetto/protozero/contiguous_memory_range.h"
#include "perfetto/protozero/scattered_stream_writer.h"

void protozero_stream_writer_new_chunk(struct protozero_stream_writer* obj) {
  auto* delegate =
      static_cast<protozero::ScatteredStreamWriter::Delegate*>(obj->delegate);
  protozero::ContiguousMemoryRange new_range = delegate->GetNewBuffer();
  protozero_stream_writer_reset(obj, new_range.begin, new_range.end);
}

uint8_t* protozero_stream_writer_new_nonzero_varint_patch(
    struct protozero_stream_writer* obj,
    uint8_t* to_patch) {
  auto* delegate =
      static_cast<protozero::ScatteredStreamWriter::Delegate*>(obj->delegate);
  memset(to_patch, 0, PROTOZERO_VARINT_PATCH_SIZE);
  return delegate->NewVarIntNonZeroPatch(to_patch);
}

void protozero_stream_writer_append_bytes_slowpath(
    struct protozero_stream_writer* obj,
    const uint8_t* src,
    size_t size) {
  size_t bytes_left = size;
  while (bytes_left > 0) {
    if (obj->cur_write_ptr >= obj->cur_chunk_end)
      protozero_stream_writer_new_chunk(obj);
    const size_t bytes_available =
        static_cast<size_t>(obj->cur_chunk_end - obj->cur_write_ptr);
    const size_t burst_size = std::min(bytes_available, bytes_left);
    protozero_stream_writer_append_bytes_unsafe(obj, src, burst_size);
    bytes_left -= burst_size;
    src += burst_size;
  }
}

uint8_t* protozero_stream_writer_reserve_bytes_slowpath(
    struct protozero_stream_writer* obj,
    size_t size) {
  if (PERFETTO_LIKELY(size > static_cast<size_t>(obj->cur_chunk_end -
                                                 obj->cur_write_ptr))) {
    protozero_stream_writer_new_chunk(obj);
  }
  return protozero_stream_writer_reserve_bytes_unsafe(obj, size);
}
