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

#ifndef INCLUDE_PERFETTO_PUBLIC_STREAM_WRITER_H_
#define INCLUDE_PERFETTO_PUBLIC_STREAM_WRITER_H_

#include <assert.h>
#include <string.h>

#include "perfetto/public/abi/stream_writer_abi.h"
#include "perfetto/public/compiler.h"

#ifdef __cplusplus
extern "C" {
#endif

// Returns the number of bytes available for writing in the current chunk.
static inline size_t perfetto_stream_writer_available_bytes(
    const struct PerfettoStreamWriter* w) {
  return PERFETTO_STATIC_CAST(size_t, w->end - w->write_ptr);
}

// Writes `size` bytes from `src` to the writer.
//
// WARNING: perfetto_stream_writer_available_bytes(`sws`) must be >= `size`.
static inline void perfetto_stream_writer_append_bytes_unsafe(
    struct PerfettoStreamWriter* w,
    const uint8_t* src,
    size_t size) {
  assert(size <= perfetto_stream_writer_available_bytes(w));
  memcpy(w->write_ptr, src, size);
  w->write_ptr += size;
}

// Writes `size` bytes from `src` to the writer.
static inline void perfetto_stream_writer_append_bytes(
    struct PerfettoStreamWriter* w,
    const uint8_t* src,
    size_t size) {
  if (PERFETTO_LIKELY(size <= perfetto_stream_writer_available_bytes(w))) {
    perfetto_stream_writer_append_bytes_unsafe(w, src, size);
  } else {
    perfetto_stream_writer_append_bytes_slowpath(w, src, size);
  }
}

// Writes the single byte `value` to the writer.
static inline void perfetto_stream_writer_append_byte(
    struct PerfettoStreamWriter* w,
    uint8_t value) {
  if (PERFETTO_UNLIKELY(perfetto_stream_writer_available_bytes(w) < 1)) {
    perfetto_stream_writer_new_chunk(w);
  }
  *w->write_ptr++ = value;
}

// Returns a pointer to an area of the chunk long `size` for writing. The
// returned area is considered already written by the writer (it will not be
// used again).
//
// WARNING: perfetto_stream_writer_available_bytes(`w`) must be >= `size`.
static inline uint8_t* perfetto_stream_writer_reserve_bytes_unsafe(
    struct PerfettoStreamWriter* w,
    size_t size) {
  uint8_t* ret = w->write_ptr;
  assert(size <= perfetto_stream_writer_available_bytes(w));
  w->write_ptr += size;
  return ret;
}

// Returns a pointer to an area of the chunk long `size` for writing. The
// returned area is considered already written by the writer (it will not be
// used again).
//
// WARNING: `size` should be smaller than the chunk size returned by the
// `delegate`.
static inline uint8_t* perfetto_stream_writer_reserve_bytes(
    struct PerfettoStreamWriter* w,
    size_t size) {
  if (PERFETTO_LIKELY(size <= perfetto_stream_writer_available_bytes(w))) {
    return perfetto_stream_writer_reserve_bytes_unsafe(w, size);
  }
  perfetto_stream_writer_reserve_bytes_slowpath(w, size);
  return w->write_ptr - size;
}

// Returns the number of bytes written to the stream writer from the start.
static inline size_t perfetto_stream_writer_written(
    struct PerfettoStreamWriter* w) {
  return w->written_previously +
         PERFETTO_STATIC_CAST(size_t, w->write_ptr - w->begin);
}

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_STREAM_WRITER_H_
