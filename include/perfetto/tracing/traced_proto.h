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

#ifndef INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_
#define INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_

#include "perfetto/base/template_util.h"
#include "perfetto/protozero/field_writer.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/tracing/event_context.h"

namespace perfetto {

// A wrapper around protozero message to allow C++ classes to specify how it
// should be serialised into trace:
//
// class Foo {
//  public:
//   void WriteIntoTrace(perfetto::TracedProto<pbzero::Foo> message) {
//     message->
//   }
// };
//
// This class also exposes EventContext to allow the classes to intern the
// necessary data.
//
// NOTE: the functionality below is not ready yet.
// TracedProto also provides a seamless integration with writing untyped
// values via TracedValue / TracedDictionary / TracedArray:
//
// - TracedValue can be converted to a TracedProto, either by callign
//   TracedValue::WriteProto<T>() or implicitly.
// - If proto message has repeating DebugAnnotation debug_annotations
//   field, it can be filled using TracedDictionary obtained from
//   TracedProto::WriteDebugAnnotations method.
template <typename MessageType>
class TracedProto {
 public:
  static_assert(std::is_base_of<protozero::Message, MessageType>::value,
                "TracedProto can be used only with protozero messages");

  static TracedProto FromProto(MessageType* event, EventContext& context) {
    return TracedProto(event, context);
  }

  TracedProto(const TracedProto&) = delete;
  TracedProto& operator=(const TracedProto&) = delete;
  TracedProto& operator=(TracedProto&&) = delete;
  TracedProto(TracedProto&&) = default;
  ~TracedProto() = default;

  MessageType* operator->() const { return event_; }

  MessageType* event() { return event_; }

  EventContext& context() const { return context_; }

 private:
  TracedProto(MessageType* event, EventContext& context)
      : event_(event), context_(context) {}

  MessageType* const event_;
  EventContext& context_;
};

namespace internal {

// TypedProtoMessage takes the protozero message (TracedProto<MessageType>),
// field description (FieldMetadata) and value and writes the given value
// into a the given field of the given protozero message.
//
// This is primarily used for inline writing of typed messages:
// TRACE_EVENT(..., pbzero::Message:kField, value);
//
// Passing template arguments directly to the function (e.g. foo<void>()) isn't
// supported until C++20, so we have to use a helper struct here.
template <class FieldMetadata>
struct TypedProtoWriter {
 private:
  using ProtoSchemaType = protozero::proto_utils::ProtoSchemaType;
  using RepetitionType = protozero::proto_utils::RepetitionType;

  static_assert(FieldMetadata::kRepetitionType !=
                    RepetitionType::kRepeatedPacked,
                "writing packed fields isn't supported yet");

 public:
  // Simple non-repeated field.
  template <class Proto, class ValueType, class F = FieldMetadata>
  static typename base::enable_if_t<
      F::kProtoFieldType != ProtoSchemaType::kMessage &&
      F::kRepetitionType == RepetitionType::kNotRepeated>
  Append(TracedProto<Proto> context, ValueType&& value) {
    protozero::internal::FieldWriter<F::kProtoFieldType>::Append(
        *context.event(), F::kFieldId, value);
  }

  // Simple repeated non-packed field.
  template <class Proto, class ValueType, class F = FieldMetadata>
  static typename base::enable_if_t<
      F::kProtoFieldType != ProtoSchemaType::kMessage &&
      F::kRepetitionType == RepetitionType::kRepeatedNotPacked>
  Append(TracedProto<Proto> context, ValueType&& value) {
    for (auto&& item : value) {
      protozero::internal::FieldWriter<F::kProtoFieldType>::Append(
          *context.event(), F::kFieldId, item);
    }
  }

  // Nested non-repeated field.
  template <class Proto, class ValueType, class F = FieldMetadata>
  static typename base::enable_if_t<
      F::kProtoFieldType == ProtoSchemaType::kMessage &&
      F::kRepetitionType == RepetitionType::kNotRepeated>
  Append(TracedProto<Proto> context, ValueType&& value) {
    // TODO(altimin): support TraceFormatTraits here.
    value.WriteIntoTrace(TracedProto<typename F::cpp_field_type>::FromProto(
        context->template BeginNestedMessage<typename F::cpp_field_type>(
            F::kFieldId),
        context.context()));
  }

  // Nested repeated non-packed field.
  template <class Proto, class ValueType, class F = FieldMetadata>
  static typename base::enable_if_t<
      F::kProtoFieldType == ProtoSchemaType::kMessage &&
      F::kRepetitionType == RepetitionType::kRepeatedNotPacked>
  Append(TracedProto<Proto> context, ValueType&& value) {
    // TODO: support TraceFormatTraits here.
    for (auto&& item : value) {
      item.WriteIntoTrace(TracedProto<typename F::cpp_field_type>::FromProto(
          context->template BeginNestedMessage<typename F::cpp_field_type>(
              F::kFieldId),
          context.context()));
    }
  }
};

}  // namespace internal

template <typename MessageType, typename FieldMetadataType, typename ValueType>
void WriteIntoTracedProto(
    TracedProto<MessageType> message,
    protozero::proto_utils::FieldMetadataVariable<FieldMetadataType>,
    ValueType&& value) {
  static_assert(
      std::is_base_of<protozero::proto_utils::FieldMetadataBase,
                      FieldMetadataType>::value,
      "Field name should be a protozero::internal::FieldMetadata<...>");
  static_assert(
      std::is_base_of<MessageType,
                      typename FieldMetadataType::message_type>::value,
      "Field's parent type should match the context.");

  internal::TypedProtoWriter<FieldMetadataType>::Append(
      std::move(message), std::forward<ValueType>(value));
}

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_
