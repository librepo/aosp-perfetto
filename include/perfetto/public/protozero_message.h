#ifndef INCLUDE_PERFETTO_PUBLIC_PROTOZERO_MESSAGE_H_
#define INCLUDE_PERFETTO_PUBLIC_PROTOZERO_MESSAGE_H_

#include <assert.h>
#include <stdint.h>
#include <string.h>

#include "perfetto/public/abi/stream_writer_abi.h"
#include "perfetto/public/compiler.h"
#include "perfetto/public/stream_writer.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#endif

#ifdef __cplusplus
extern "C" {
#endif

// The number of bytes reserved by this implementation to encode a protobuf type
// 2 field size as var-int.
#define PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE 4

// Points to the memory used by a `protozero_message` for writing.
struct protozero_message_writer {
  struct PerfettoStreamWriter writer;
};

struct protozero_message {
  // Pointer to a non-aligned pre-reserved var-int slot of
  // PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE bytes. If not NULL,
  // protozero_length_buf_finalize() will write the size of proto-encoded
  // message in the pointed memory region.
  uint8_t* size_field;

  // Current size of the buffer.
  uint32_t size;

  struct protozero_message_writer* writer;

  struct protozero_message* nested;
  struct protozero_message* parent;
};

static inline void protozero_message_init(
    struct protozero_message* msg,
    struct protozero_message_writer* writer) {
  msg->size_field = NULL;
  msg->size = 0;
  msg->writer = writer;
  msg->nested = NULL;
  msg->parent = NULL;
}

static inline void protozero_message_patch(struct protozero_message* msg) {
  static_assert(
      PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE == PERFETTO_VARINT_PATCH_SIZE,
      "PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE doesn't match patch size");
  msg->size_field = perfetto_stream_writer_new_nonzero_varint_patch(
      &msg->writer->writer, msg->size_field);
}

static inline void protozero_message_patch_stack(
    struct protozero_message* msg) {
  uint8_t* const cur_range_end = msg->writer->writer.end;
  uint8_t* const cur_range_begin = msg->writer->writer.begin;
  while (msg && cur_range_begin <= msg->size_field &&
         msg->size_field < cur_range_end) {
    protozero_message_patch(msg);
    msg = msg->parent;
  }
}

static inline void protozero_message_append_bytes(struct protozero_message* msg,
                                                  const uint8_t* begin,
                                                  size_t size) {
  if (PERFETTO_UNLIKELY(size > perfetto_stream_writer_available_bytes(
                                   &msg->writer->writer))) {
    protozero_message_patch_stack(msg);
  }
  perfetto_stream_writer_append_bytes(&msg->writer->writer, begin, size);
  msg->size += size;
}

static inline void protozero_message_append_byte(struct protozero_message* msg,
                                                 uint8_t value) {
  protozero_message_append_bytes(msg, &value, 1);
}

static inline void protozero_message_append_varint(
    struct protozero_message* msg,
    uint64_t value) {
  uint8_t byte;

  while (value >= 0x80) {
    byte = (value & 0x7f) | 0x80;
    protozero_message_append_byte(msg, byte);
    value >>= 7;
  }
  byte = value & 0x7f;
  protozero_message_append_byte(msg, byte);
}

enum protozero_proto_wire_type {
  PROTOZERO_PROTO_WIRE_TYPE_VARINT = 0,
  PROTOZERO_PROTO_WIRE_TYPE_DELIMITED = 2,
};

static inline uint32_t perfetto_proto_make_tag(
    int32_t field_id,
    enum protozero_proto_wire_type wire_type) {
  return (((uint32_t)(field_id)) << 3) | (uint32_t)(wire_type);
}

static inline void protozero_message_append_type0_field(
    struct protozero_message* msg,
    int32_t field_id,
    uint64_t value) {
  protozero_message_append_varint(
      msg, perfetto_proto_make_tag(field_id, PROTOZERO_PROTO_WIRE_TYPE_VARINT));
  protozero_message_append_varint(msg, value);
}

static inline void protozero_message_append_type2_field(
    struct protozero_message* msg,
    int32_t field_id,
    const uint8_t* data,
    size_t size) {
  protozero_message_append_varint(
      msg,
      perfetto_proto_make_tag(field_id, PROTOZERO_PROTO_WIRE_TYPE_DELIMITED));
  protozero_message_append_varint(msg, size);

  protozero_message_append_bytes(msg, data, size);
}

static inline void protozero_message_append_c_str_field(
    struct protozero_message* msg,
    int32_t field_id,
    const char* c_str) {
  protozero_message_append_type2_field(msg, field_id, (const uint8_t*)c_str,
                                       strlen(c_str));
}

static inline void protozero_message_begin_nested(
    struct protozero_message* parent,
    struct protozero_message* nested,
    int32_t field_id) {
  protozero_message_append_varint(
      parent,
      perfetto_proto_make_tag(field_id, PROTOZERO_PROTO_WIRE_TYPE_DELIMITED));

  protozero_message_init(nested, parent->writer);
  if (PERFETTO_UNLIKELY(
          PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE >
          perfetto_stream_writer_available_bytes(&parent->writer->writer))) {
    protozero_message_patch_stack(parent);
  }
  nested->size_field = (uint8_t*)perfetto_stream_writer_reserve_bytes(
      &nested->writer->writer, PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE);
  nested->parent = parent;
  parent->size += PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE;
  parent->nested = nested;
}

static inline size_t protozero_message_finalize(struct protozero_message* msg);

static inline void protozero_message_end_nested(
    struct protozero_message* parent) {
  parent->size += protozero_message_finalize(parent->nested);
  parent->nested = NULL;
}

static inline size_t protozero_message_finalize(struct protozero_message* msg) {
  if (msg->nested)
    protozero_message_end_nested(msg);

  // Write the length of the nested message a posteriori, using a leading-zero
  // redundant varint encoding.
  if (msg->size_field) {
    uint32_t size_to_write;
    size_to_write = msg->size;
    for (size_t i = 0; i < PROTOZERO_MESSAGE_LENGTH_FIELD_SIZE; i++) {
      const uint8_t msb = (i < 3) ? 0x80 : 0;
      msg->size_field[i] = (size_to_write & 0xFF) | msb;
      size_to_write >>= 7;
    }
    msg->size_field = NULL;
  }

  return msg->size;
}

#ifdef __cplusplus
}
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_PROTOZERO_MESSAGE_H_
