#include "perfetto/protozero/message.h"

#ifndef INCLUDE_PERFETTO_PROTOZERO_FOOBAR_H_
#define INCLUDE_PERFETTO_PROTOZERO_FOOBAR_H_

namespace protozero {
namespace internal {

enum class FieldType {
  kBool,
  kInt32,
  kInt64,
  kUint32,
  kUint64,
  kSint32,
  kSint64,
  kFixed64,
  kFixed32,
  kSfixed32,
  kSfixed64,
  kFloat,
  kDouble,
  kTinyEnum,
  kEnum,
  kString,
  kBytes,
  kMessage,
};

constexpr bool IsSimpleFieldType(FieldType field_type) {
  return field_type != FieldType::kMessage;
}

enum class RepetitionType {
  kNotRepeated,
  kRepeatedPacked,
  kRepeatedNotPacked,
};

template <FieldType field_type>
struct SimpleFieldWriter;

template <>
struct SimpleFieldWriter<FieldType::kDouble> {
  inline static void Write(Message& message, uint32_t field_id, double value) {
    message.AppendFixed(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kFloat> {
  inline static void Write(Message& message, uint32_t field_id, float value) {
    message.AppendFixed(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kBool> {
  inline static void Write(Message& message, uint32_t field_id, bool value) {
    message.AppendTinyVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kInt32> {
  inline static void Write(Message& message, uint32_t field_id, int32_t value) {
    message.AppendVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kInt64> {
  inline static void Write(Message& message, uint32_t field_id, int64_t value) {
    message.AppendVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kUint32> {
  inline static void Write(Message& message,
                           uint32_t field_id,
                           uint32_t value) {
    message.AppendVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kUint64> {
  inline static void Write(Message& message,
                           uint32_t field_id,
                           uint64_t value) {
    message.AppendVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kSint32> {
  inline static void Write(Message& message, uint32_t field_id, int32_t value) {
    message.AppendSignedVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kSint64> {
  inline static void Write(Message& message, uint32_t field_id, int64_t value) {
    message.AppendSignedVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kFixed32> {
  inline static void Write(Message& message,
                           uint32_t field_id,
                           uint32_t value) {
    message.AppendFixed(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kFixed64> {
  inline static void Write(Message& message,
                           uint32_t field_id,
                           uint64_t value) {
    message.AppendFixed(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kSfixed32> {
  inline static void Write(Message& message, uint32_t field_id, int32_t value) {
    message.AppendFixed(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kSfixed64> {
  inline static void Write(Message& message, uint32_t field_id, int64_t value) {
    message.AppendFixed(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kTinyEnum> {
  template <typename EnumType>
  inline static void Write(Message& message,
                           uint32_t field_id,
                           EnumType value) {
    message.AppendTinyVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kEnum> {
  template <typename EnumType>
  inline static void Write(Message& message,
                           uint32_t field_id,
                           EnumType value) {
    // FIXME: use AppendTinyVarInt here.
    message.AppendVarInt(field_id, value);
  }
};

template <>
struct SimpleFieldWriter<FieldType::kString> {
  inline static void Write(Message& message,
                           uint32_t field_id,
                           const char* data,
                           size_t size) {
    message.AppendBytes(field_id, data, size);
  }

  inline static void Write(Message& message,
                           uint32_t field_id,
                           const std::string& value) {
    message.AppendBytes(field_id, value.data(), value.size());
  }
};

template <>
struct SimpleFieldWriter<FieldType::kBytes> {
  inline static void Write(Message& message,
                           uint32_t field_id,
                           const uint8_t* data,
                           size_t size) {
    message.AppendBytes(field_id, data, size);
  }

  inline static void Write(Message& message,
                           uint32_t field_id,
                           const std::string& value) {
    message.AppendBytes(field_id, value.data(), value.size());
  }
};

}  // namespace internal
}  // namespace protozero

#endif  // INCLUDE_PERFETTO_PROTOZERO_FOOBAR_H_
