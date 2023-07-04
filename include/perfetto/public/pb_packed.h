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

#ifndef INCLUDE_PERFETTO_PUBLIC_PB_PACKED_H_
#define INCLUDE_PERFETTO_PUBLIC_PB_PACKED_H_

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "perfetto/public/compiler.h"
#include "perfetto/public/pb_msg.h"
#include "perfetto/public/pb_utils.h"

// This file provides two ways of serializing packed repeated fields:
// * `struct PerfettoPbPackedMsg`: These behave as protozero nested messages and
//   allow zero-copy serialization. A protobuf message that has a packed
//   repeated field provides begin and end operations that accept a
//   PerfettoPbPackedMsg. The downside of this approach is that (like all
//   protozero nested messages), it reserves 4 bytes to encode the length, so it
//   might add overhead for lots of small messages.
// * `struct PerfettoPbPackedMalloc`: These provide a small buffer that might
//   grow with malloc, if required. They involve extra copies, but in case of
//   small messages provide the best performance and trace size.

// ***
// Sample usage of PerfettoPbPackedMsg*
// ***
// ```
// struct PerfettoPbPackedMsgUint64 f;
// PROTO_begin_FIELD_NAME(&msg, &f);
// PerfettoPbPackedMsgUint64Append(&f, 1);
// PerfettoPbPackedMsgUint64Append(&f, 2);
// PROTO_end_FIELD_NAME(&msg, &f);
// ```

// ***
// Implementations of struct PerfettoPbPackedMsg for all supported field types.
// ***
struct PerfettoPbPackedMsgUint64 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgUint64Append(
    struct PerfettoPbPackedMsgUint64* buf,
    uint64_t value) {
  PerfettoPbMsgAppendVarInt(&buf->msg, value);
}

struct PerfettoPbPackedMsgUint32 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgUint32Append(
    struct PerfettoPbPackedMsgUint32* buf,
    uint32_t value) {
  PerfettoPbMsgAppendVarInt(&buf->msg, value);
}

struct PerfettoPbPackedMsgInt64 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgInt64Append(
    struct PerfettoPbPackedMsgInt64* buf,
    int64_t value) {
  PerfettoPbMsgAppendVarInt(&buf->msg, PERFETTO_STATIC_CAST(uint64_t, value));
}

struct PerfettoPbPackedMsgInt32 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgInt32Append(
    struct PerfettoPbPackedMsgInt32* buf,
    int32_t value) {
  PerfettoPbMsgAppendVarInt(&buf->msg, PERFETTO_STATIC_CAST(uint64_t, value));
}

struct PerfettoPbPackedMsgSint64 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgSint64Append(
    struct PerfettoPbPackedMsgSint64* buf,
    int64_t value) {
  uint64_t encoded = PerfettoPbZigZagEncode64(value);
  PerfettoPbMsgAppendVarInt(&buf->msg, encoded);
}

struct PerfettoPbPackedMsgSint32 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgSint32Append(
    struct PerfettoPbPackedMsgSint32* buf,
    int32_t value) {
  uint64_t encoded =
      PerfettoPbZigZagEncode64(PERFETTO_STATIC_CAST(int64_t, value));
  PerfettoPbMsgAppendVarInt(&buf->msg, encoded);
}

struct PerfettoPbPackedMsgFixed64 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgFixed64Append(
    struct PerfettoPbPackedMsgFixed64* buf,
    uint64_t value) {
  PerfettoPbMsgAppendFixed64(&buf->msg, value);
}

struct PerfettoPbPackedMsgFixed32 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgFixed32Append(
    struct PerfettoPbPackedMsgFixed32* buf,
    uint32_t value) {
  PerfettoPbMsgAppendFixed32(&buf->msg, value);
}

struct PerfettoPbPackedMsgSfixed64 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgSfixed64Append(
    struct PerfettoPbPackedMsgSfixed64* buf,
    int64_t value) {
  uint64_t encoded;
  memcpy(&encoded, &value, sizeof(encoded));
  PerfettoPbMsgAppendFixed64(&buf->msg, encoded);
}

struct PerfettoPbPackedMsgSfixed32 {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgSfixed32Append(
    struct PerfettoPbPackedMsgSfixed32* buf,
    int32_t value) {
  uint32_t encoded;
  memcpy(&encoded, &value, sizeof(encoded));
  PerfettoPbMsgAppendFixed32(&buf->msg, encoded);
}

struct PerfettoPbPackedMsgDouble {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgDoubleAppend(
    struct PerfettoPbPackedMsgDouble* buf,
    double value) {
  uint64_t encoded;
  memcpy(&encoded, &value, sizeof(encoded));
  PerfettoPbMsgAppendFixed64(&buf->msg, encoded);
}

struct PerfettoPbPackedMsgFloat {
  struct PerfettoPbMsg msg;
};
static inline void PerfettoPbPackedMsgFloatAppend(
    struct PerfettoPbPackedMsgFloat* buf,
    float value) {
  uint32_t encoded;
  memcpy(&encoded, &value, sizeof(encoded));
  PerfettoPbMsgAppendFixed32(&buf->msg, encoded);
}

// ***
// Sample usage of PerfettoPbPackedMalloc*
// ***
// ```
// struct PerfettoPbPackedMallocUint64 f;
// PerfettoPbPackedMallocInit(&f.buf);
// PerfettoPbPackedMallocUint64Append(&f, 1);
// PerfettoPbPackedMallocUint64Append(&f, 2);
// PROTO_set_packed_FIELD_NAME(&msg, &f);
// PerfettoPbPackedMallocReset(&f.buf);
// ```

// ***
// Implementation of struct PerfettoPbPackedMalloc.
// ***

// Largest size of element supported by PerfettoPbPackedMalloc. Big enough for
// 64-bit varint, fixed64 and fixed32.
#define PERFETTO_PB_PACKED_MALLOC_MAX_ELEMENT_SIZE \
  PERFETTO_PB_VARINT_MAX_SIZE_64
// The whole structure takes 8192 kbytes.
#define PERFETTO_PB_PACKED_MALLOC_INLINE_SIZE \
  ((8192 - 4 * (sizeof(uint8_t*))) / sizeof(uint64_t))
struct PerfettoPbPackedMalloc {
  uint8_t* begin;
  uint8_t* end;
  uint8_t* write_ptr;
  uint8_t* heap_buf;
  uint64_t inline_buf[PERFETTO_PB_PACKED_MALLOC_INLINE_SIZE];
};

static inline void PerfettoPbPackedMallocReset(
    struct PerfettoPbPackedMalloc* buf) {
  free(buf->heap_buf);
  buf->heap_buf = PERFETTO_NULL;
  buf->begin = PERFETTO_REINTERPRET_CAST(uint8_t*, &buf->inline_buf[0]);
  buf->end = PERFETTO_REINTERPRET_CAST(
      uint8_t*, &buf->inline_buf[PERFETTO_PB_PACKED_MALLOC_INLINE_SIZE]);
  buf->write_ptr = buf->begin;
}

static inline void PerfettoPbPackedMallocInit(
    struct PerfettoPbPackedMalloc* buf) {
  buf->heap_buf = PERFETTO_NULL;
  PerfettoPbPackedMallocReset(buf);
}

static inline bool PerfettoPbPackedMallocGrow(
    struct PerfettoPbPackedMalloc* buf) {
  size_t write_off = PERFETTO_STATIC_CAST(size_t, buf->write_ptr - buf->begin);
  size_t old_size = PERFETTO_STATIC_CAST(size_t, buf->end - buf->begin);
  size_t new_size = old_size < 65536 ? (old_size * 2) : (old_size * 3 / 2);
  new_size = (new_size + 4096 - 1) & (4096 - 1);
  if (buf->heap_buf == PERFETTO_NULL) {
    uint8_t* new_buf = PERFETTO_REINTERPRET_CAST(uint8_t*, malloc(new_size));
    if (!new_buf) {
      return false;
    }
    buf->heap_buf = new_buf;
    memcpy(buf->heap_buf, buf->begin, old_size);
  } else {
    uint8_t* new_buf =
        PERFETTO_REINTERPRET_CAST(uint8_t*, realloc(buf->heap_buf, new_size));
    if (!new_buf) {
      return false;
    }
    buf->heap_buf = new_buf;
  }
  buf->begin = buf->heap_buf;
  buf->end = buf->begin + new_size;
  buf->write_ptr = buf->begin + write_off;
  return true;
}

static inline bool PerfettoPbPackedMallocGrowIfNeeded(
    struct PerfettoPbPackedMalloc* buf) {
  if (PERFETTO_UNLIKELY(buf->write_ptr +
                            PERFETTO_PB_PACKED_MALLOC_MAX_ELEMENT_SIZE >
                        buf->end)) {
    return PerfettoPbPackedMallocGrow(buf);
  }
  return true;
}

static inline size_t PerfettoPbPackedMallocSize(
    const struct PerfettoPbPackedMalloc* buf) {
  return PERFETTO_STATIC_CAST(size_t, buf->write_ptr - buf->begin);
}

static inline void* PerfettoPbPackedMallocData(
    const struct PerfettoPbPackedMalloc* buf) {
  return buf->begin;
}

// ***
// Implementations of struct PerfettoPbPackedMalloc for all supported field
// types.
// ***

struct PerfettoPbPackedMallocUint64 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocUint64Append(
    struct PerfettoPbPackedMallocUint64* buf,
    uint64_t value) {
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  buf->buf.write_ptr = PerfettoPbWriteVarInt(value, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocUint32 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocUint32Append(
    struct PerfettoPbPackedMallocUint32* buf,
    uint32_t value) {
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  buf->buf.write_ptr = PerfettoPbWriteVarInt(value, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocInt64 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocInt64Append(
    struct PerfettoPbPackedMallocInt64* buf,
    int64_t value) {
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  buf->buf.write_ptr = PerfettoPbWriteVarInt(
      PERFETTO_STATIC_CAST(uint64_t, value), buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocInt32 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocInt32Append(
    struct PerfettoPbPackedMallocInt32* buf,
    int32_t value) {
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  buf->buf.write_ptr = PerfettoPbWriteVarInt(
      PERFETTO_STATIC_CAST(uint64_t, value), buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocSint64 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocSint64Append(
    struct PerfettoPbPackedMallocSint64* buf,
    int64_t value) {
  uint64_t encoded;
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  encoded = PerfettoPbZigZagEncode64(value);
  buf->buf.write_ptr = PerfettoPbWriteVarInt(encoded, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocSint32 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocSint32Append(
    struct PerfettoPbPackedMallocSint32* buf,
    int32_t value) {
  uint32_t encoded;
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  encoded = PerfettoPbZigZagEncode32(value);
  buf->buf.write_ptr = PerfettoPbWriteVarInt(
      PERFETTO_STATIC_CAST(uint64_t, encoded), buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocFixed64 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocFixed64Append(
    struct PerfettoPbPackedMallocFixed64* buf,
    uint64_t value) {
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  buf->buf.write_ptr = PerfettoPbWriteFixed64(value, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocFixed32 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocFixed32Append(
    struct PerfettoPbPackedMallocFixed32* buf,
    uint32_t value) {
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  buf->buf.write_ptr = PerfettoPbWriteFixed32(value, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocSfixed64 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocSfixed64Append(
    struct PerfettoPbPackedMallocSfixed64* buf,
    int64_t value) {
  uint64_t encoded;
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  memcpy(&encoded, &value, sizeof(encoded));
  buf->buf.write_ptr = PerfettoPbWriteFixed64(encoded, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocSfixed32 {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocSfixed32Append(
    struct PerfettoPbPackedMallocSfixed32* buf,
    int32_t value) {
  uint32_t encoded;
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  memcpy(&encoded, &value, sizeof(encoded));
  buf->buf.write_ptr = PerfettoPbWriteFixed32(encoded, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocDouble {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocDoubleAppend(
    struct PerfettoPbPackedMallocDouble* buf,
    double value) {
  uint64_t encoded;
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  memcpy(&encoded, &value, sizeof(encoded));
  buf->buf.write_ptr = PerfettoPbWriteFixed64(encoded, buf->buf.write_ptr);
  return true;
}

struct PerfettoPbPackedMallocFloat {
  struct PerfettoPbPackedMalloc buf;
};
static inline bool PerfettoPbPackedMallocFloatAppend(
    struct PerfettoPbPackedMallocFloat* buf,
    float value) {
  uint32_t encoded;
  if (!PerfettoPbPackedMallocGrowIfNeeded(&buf->buf))
    return false;
  memcpy(&encoded, &value, sizeof(encoded));
  buf->buf.write_ptr = PerfettoPbWriteFixed32(encoded, buf->buf.write_ptr);
  return true;
}

#endif  // INCLUDE_PERFETTO_PUBLIC_PB_PACKED_H_
