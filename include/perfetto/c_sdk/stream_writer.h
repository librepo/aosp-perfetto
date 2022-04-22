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

// Writes `size` bytes from `src` to the writer.
//
// WARNING: protozero_stream_writer_available_bytes(`sws`) must be >= `size`.
static inline void protozero_stream_writer_append_bytes_unsafe(
    struct protozero_stream_writer* w,
    const uint8_t* src,
    size_t size) {
  memcpy(w->write_ptr, src, size);
  w->write_ptr += size;
}

// Returns the number of bytes available for writing in the current chunk.
static inline size_t protozero_stream_writer_available_bytes(
    const struct protozero_stream_writer* w) {
  return (size_t)(w->end - w->write_ptr);
}

// Writes `size` bytes from `src` to the writer.
static inline void protozero_stream_writer_append_bytes(
    struct protozero_stream_writer* w,
    const uint8_t* src,
    size_t size) {
  if (PERFETTO_LIKELY(size <= protozero_stream_writer_available_bytes(w))) {
    protozero_stream_writer_append_bytes_unsafe(w, src, size);
  } else {
    protozero_stream_writer_append_bytes_slowpath(w, src, size);
  }
}

// Writes the single byte `value` to the writer.
static inline void protozero_stream_writer_append_byte(
    struct protozero_stream_writer* w,
    uint8_t value) {
  if (w->write_ptr >= w->end) {
    protozero_stream_writer_new_chunk(w);
  }
  *w->write_ptr++ = value;
}

// Returns a pointer to an area of the chunk long `size` for writing. The
// returned area is considered already written by the writer (it will not be
// used again).
//
// WARNING: protozero_stream_writer_available_bytes(`w`) must be >= `size`.
static inline uint8_t* protozero_stream_writer_reserve_bytes_unsafe(
    struct protozero_stream_writer* w,
    size_t size) {
  uint8_t* ret = w->write_ptr;
  w->write_ptr += size;
  return ret;
}

// Returns a pointer to an area of the chunk long `size` for writing. The
// returned area is considered already written by the writer (it will not be
// used again).
//
// WARNING: `size` should be smaller than the chunk size returned by the
// `delegate`.
static inline uint8_t* protozero_stream_writer_reserve_bytes(
    struct protozero_stream_writer* w,
    size_t size) {
  if (PERFETTO_LIKELY(size <= protozero_stream_writer_available_bytes(w))) {
    return protozero_stream_writer_reserve_bytes_unsafe(w, size);
  }
  protozero_stream_writer_reserve_bytes_slowpath(w, size);
  return w->write_ptr - size;
}

#ifdef __cplusplus
}
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif  // INCLUDE_PERFETTO_C_SDK_STREAM_WRITER_H_
