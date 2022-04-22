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

#ifndef INCLUDE_PERFETTO_C_SDK_ABI_LENGTH_BUF_H_
#define INCLUDE_PERFETTO_C_SDK_ABI_LENGTH_BUF_H_

#include "stddef.h"

#include "perfetto/c_sdk/stream_writer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PROTOZERO_LENGTH_BUF_SIZE_LEN 4

// Useful type to write a type-2 protobuf field.
struct protozero_length_buf {
  // [optional] Pointer to a non-aligned pre-reserved var-int slot of
  // PROTOZERO_LENGTH_BUF_SIZE_LEN bytes. When set,
  // protozero_length_buf_finalize() will write the size of proto-encoded
  // message in the pointed memory region.
  uint8_t* size_field;

  // Current size of the buffer.
  uint32_t size;

  uint32_t size_already_written;

  struct protozero_length_buf* nested;
};

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_C_SDK_ABI_LENGTH_BUF_H_
