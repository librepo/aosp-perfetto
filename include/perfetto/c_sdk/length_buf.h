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

#ifndef INCLUDE_PERFETTO_C_SDK_LENGTH_BUF_H_
#define INCLUDE_PERFETTO_C_SDK_LENGTH_BUF_H_

#include "perfetto/c_sdk/abi/length_buf.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#endif

#ifdef __cplusplus
extern "C" {
#endif

static inline void protozero_length_buf_init(struct protozero_length_buf* buf) {
  buf->size = 0;
  buf->size_field = NULL;
  buf->size_already_written = 0;
  buf->nested = NULL;
}

static inline void protozero_length_buf_end_nested(
    struct protozero_length_buf* buf);

static inline uint32_t protozero_length_buf_finalize(
    struct protozero_length_buf* buf) {
  if (buf->nested)
    protozero_length_buf_end_nested(buf);

  // Write the length of the nested message a posteriori, using a leading-zero
  // redundant varint encoding.
  if (buf->size_field) {
    uint32_t size_to_write = buf->size - buf->size_already_written;
    for (size_t i = 0; i < PROTOZERO_LENGTH_BUF_SIZE_LEN; i++) {
      const uint8_t msb = (i < 3) ? 0x80 : 0;
      buf->size_field[i] = (size_to_write & 0xFF) | msb;
      size_to_write >>= 7;
    }
    buf->size_field = NULL;
  }

  return buf->size;
}

static inline void protozero_length_buf_end_nested(
    struct protozero_length_buf* buf) {
  buf->size += protozero_length_buf_finalize(buf->nested);
  buf->nested = NULL;
}

#ifdef __cplusplus
}
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif  // INCLUDE_PERFETTO_C_SDK_LENGTH_BUF_H_
