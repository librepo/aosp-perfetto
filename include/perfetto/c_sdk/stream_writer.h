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

#ifndef INCLUDE_PERFETTO_C_SDK_STREAM_WRITER_H_
#define INCLUDE_PERFETTO_C_SDK_STREAM_WRITER_H_

#include <string.h>

#include "perfetto/c_sdk/abi/stream_writer.h"
#include "perfetto/c_sdk/compiler.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Initializes an empty writer, which uses `delegate` to get new chunks.
static inline void protozero_stream_writer_init(
    struct protozero_stream_writer* obj,
    void* delegate) {
  obj->delegate = delegate;
  obj->cur_chunk_begin = NULL;
  obj->cur_chunk_end = NULL;
  obj->cur_write_ptr = NULL;
  obj->written_previously = 0;
}

// Assigns a new chunk to the writer. The new chunk starts at `begin`
// (inclusive) and terminates at `end` (non-inclusive, STL-style).
static inline void protozero_stream_writer_reset(
    struct protozero_stream_writer* obj,
    uint8_t* begin,
    uint8_t* end) {
  obj->written_previously +=
      (size_t)(obj->cur_write_ptr - obj->cur_chunk_begin);
  obj->cur_write_ptr = obj->cur_chunk_begin = begin;
  obj->cur_chunk_end = end;
}

// Writes `size` bytes from `src` to the writer.
//
// WARNING: the caller must make sure that `size` bytes can fit in the current
// chunk without expansion.
static inline void protozero_stream_writer_append_bytes_unsafe(
    struct protozero_stream_writer* obj,
    const uint8_t* src,
    size_t size) {
  memcpy(obj->cur_write_ptr, src, size);
  obj->cur_write_ptr += size;
}

// Returns the number of bytes available for writing in the current chunk.
static inline size_t protozero_stream_writer_available_bytes(
    const struct protozero_stream_writer* obj) {
  return (size_t)(obj->cur_chunk_end - obj->cur_write_ptr);
}

// Writes `size` bytes from `src` to the writer.
static inline void protozero_stream_writer_append_bytes(
    struct protozero_stream_writer* obj,
    const uint8_t* begin,
    size_t size) {
  if (PERFETTO_LIKELY(size <= protozero_stream_writer_available_bytes(obj))) {
    protozero_stream_writer_append_bytes_unsafe(obj, begin, size);
  } else {
    protozero_stream_writer_append_bytes_slowpath(obj, begin, size);
  }
}

// Writes the single byte `value` to the writer.
static inline void protozero_stream_writer_append_byte(
    struct protozero_stream_writer* obj,
    uint8_t value) {
  if (obj->cur_write_ptr >= obj->cur_chunk_end)
    protozero_stream_writer_new_chunk(obj);
  *obj->cur_write_ptr++ = value;
}

// Returns a pointer to an area of the chunk long `size` for writing. The
// returned area is considered already written by the writer (it will not be
// used again).
//
// WARNING: the caller must make sure that `size` bytes can fit in the current
// chunk without expansion.
static inline uint8_t* protozero_stream_writer_reserve_bytes_unsafe(
    struct protozero_stream_writer* obj,
    size_t size) {
  uint8_t* ret = obj->cur_write_ptr;
  obj->cur_write_ptr += size;
  return ret;
}

// Returns a pointer to an area of the chunk long `size` for writing. The
// returned area is considered already written by the writer (it will not be
// used again).
//
// WARNING: `size` should be smaller than the chunk size returned by the
// `delegate`.
static inline uint8_t* protozero_stream_writer_reserve_bytes(
    struct protozero_stream_writer* obj,
    size_t size) {
  if (PERFETTO_LIKELY(size <= protozero_stream_writer_available_bytes(obj))) {
    return protozero_stream_writer_reserve_bytes_unsafe(obj, size);
  }
  return protozero_stream_writer_reserve_bytes_slowpath(obj, size);
}

#ifdef __cplusplus
}
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif  // INCLUDE_PERFETTO_C_SDK_STREAM_WRITER_H_
