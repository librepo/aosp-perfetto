/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "perfetto/protozero/message.h"

#ifndef INCLUDE_PERFETTO_PROTOZERO_FIELD_MESSAGE_WRITER_H_
#define INCLUDE_PERFETTO_PROTOZERO_FIELD_MESSAGE_WRITER_H_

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

// Provide a common base struct for all templated FieldMetadata types to allow
// simple checks if a given type is a FieldMetadata or not.
struct FieldMetadataBase {
  constexpr FieldMetadataBase() = default;
};

template <int field_id,
          RepetitionType repetition_type,
          FieldType field_type,
          typename Type,
          typename ParentType>
struct FieldMetadata : public FieldMetadataBase {
  constexpr FieldMetadata() = default;

  static constexpr int kFieldId = field_id;
  static constexpr RepetitionType kRepetitionType = repetition_type;
  static constexpr FieldType kFieldType = field_type;
  using type = Type;
  using parent_type = ParentType;
};

// Ideally we would create variables of FieldMetadata<...> type directly,
// but before C++17's support for constexpr inline variables arrive, we have to
// actually use pointers to inline functions instead to avoid having to define
// symbols in *.pbzero.cc files.
//
// Note: protozero bindings will generate Message::kFieldName variable and then
// they can be passed to TRACE_EVENT macro for inline writing of typed messages.
// The fact that the former can be passed to the latter is a part of the stable
// API, while the particular type is not and users should not rely on it.
template <typename T>
using FieldMetadataVariable = T (*)(void);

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

#endif  // INCLUDE_PERFETTO_PROTOZERO_FIELD_MESSAGE_WRITER_H_
