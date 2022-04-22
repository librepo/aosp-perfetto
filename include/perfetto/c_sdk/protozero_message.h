#ifndef INCLUDE_PERFETTO_C_SDK_PROTOZERO_MESSAGE_H_
#define INCLUDE_PERFETTO_C_SDK_PROTOZERO_MESSAGE_H_

#include <stdint.h>
#include <string.h>

#include "perfetto/c_sdk/abi/length_buf.h"
#include "perfetto/c_sdk/length_buf.h"
#include "perfetto/c_sdk/stream_writer.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#endif

#ifdef __cplusplus
extern "C" {
#endif

struct protozero_message {
  struct protozero_length_buf buf;
  struct protozero_stream_writer* stream_writer;
};

static inline void protozero_message_init(struct protozero_message* msg) {
  protozero_length_buf_init(&msg->buf);
  msg->stream_writer = NULL;
}

static inline void protozero_message_append_bytes(struct protozero_message* msg,
                                                  const uint8_t* begin,
                                                  size_t size) {
  protozero_stream_writer_append_bytes(msg->stream_writer, begin, size);
  msg->buf.size += size;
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
    struct protozero_message* msg,
    struct protozero_message* nested,
    int32_t field_id) {
  protozero_message_append_varint(
      msg,
      perfetto_proto_make_tag(field_id, PROTOZERO_PROTO_WIRE_TYPE_DELIMITED));

  nested->stream_writer = msg->stream_writer;
  protozero_message_init(nested);
  nested->buf.size_field = (uint8_t*)protozero_stream_writer_reserve_bytes(
      msg->stream_writer, PROTOZERO_LENGTH_BUF_SIZE_LEN);
  msg->buf.size += PROTOZERO_LENGTH_BUF_SIZE_LEN;
  msg->buf.nested = &nested->buf;
}

static inline void protozero_message_end_nested(struct protozero_message* msg) {
  protozero_length_buf_end_nested(&msg->buf);
}

static inline void protozero_message_finalize(struct protozero_message* msg) {
  protozero_length_buf_finalize(&msg->buf);
}

#ifdef __cplusplus
}
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif  // INCLUDE_PERFETTO_C_SDK_PROTOZERO_MESSAGE_H_
