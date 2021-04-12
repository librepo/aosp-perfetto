#ifndef INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_
#define INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_

#include "perfetto/base/template_util.h"
#include "perfetto/protozero/field_message_writer.h"
#include "perfetto/tracing/event_context.h"

namespace perfetto {

// A wrapper
template <class T>
class TracedProto {
  static_assert(std::is_base_of<protozero::Message, T>::value,
                "TracedProto can be used only with protozero messages");

 public:
  static TracedProto FromProto(T* event, EventContext& context) {
    return TracedProto(event, context);
  }

  TracedProto(const TracedProto&) = delete;
  TracedProto& operator=(const TracedProto&) = delete;
  TracedProto& operator=(TracedProto&&) = delete;
  TracedProto(TracedProto&&) = default;
  ~TracedProto() = default;

  T* operator->() const { return event_; }

  T* event() { return event_; }

  EventContext& context() const { return context_; }

 private:
  TracedProto(T* event, EventContext& context)
      : event_(event), context_(context) {}

  T* const event_;
  EventContext& context_;
};

namespace internal {

// Passing template arguments directly to the function (e.g. foo<void>()) isn't
// supported until C++20, so we have to use a helper struct here.
template <class Field>
struct TypedProtoWriter {
  static_assert(Field::kRepetitionType !=
                    protozero::internal::RepetitionType::kRepeatedPacked,
                "writing packed fields isn't supported yet");

  // Simple non-repeated field.
  template <class Proto, class T, class F = Field>
  static typename base::enable_if_t<
      protozero::internal::IsSimpleFieldType(F::kFieldType) &&
      F::kRepetitionType == protozero::internal::RepetitionType::kNotRepeated>
  Write(TracedProto<Proto> context, T&& value) {
    protozero::internal::SimpleFieldWriter<F::kFieldType>::Write(
        *context.event(), F::kFieldId, value);
  }

  // Simple repeated non-packed field.
  template <class Proto, class T, class F = Field>
  static typename base::enable_if_t<
      protozero::internal::IsSimpleFieldType(F::kFieldType) &&
      F::kRepetitionType ==
          protozero::internal::RepetitionType::kRepeatedNotPacked>
  Write(TracedProto<Proto> context, T&& value) {
    for (auto&& item : value) {
      protozero::internal::SimpleFieldWriter<F::kFieldType>::Write(
          *context.event(), F::kFieldId, item);
    }
  }

  // Nested non-repeated field.
  template <class Proto, class T, class F = Field>
  static typename base::enable_if_t<
      !protozero::internal::IsSimpleFieldType(F::kFieldType) &&
      F::kRepetitionType == protozero::internal::RepetitionType::kNotRepeated>
  Write(TracedProto<Proto> context, T&& value) {
    // TODO: support TraceFormatTraits here.
    value.WriteIntoTrace(TracedProto<typename F::type>::FromProto(
        context->template BeginNestedMessage<typename F::type>(F::kFieldId),
        context.context()));
  }

  // Nested repeated non-packed field.
  template <class Proto, class T, class F = Field>
  static typename base::enable_if_t<
      !protozero::internal::IsSimpleFieldType(F::kFieldType) &&
      F::kRepetitionType ==
          protozero::internal::RepetitionType::kRepeatedNotPacked>
  Write(TracedProto<Proto> context, T&& value) {
    // TODO: support TraceFormatTraits here.
    for (auto&& item : value) {
      value.WriteIntoTrace(
          TracedProto<typename F::type>::FromProto(
              context->template BeginNestedMessage<typename F::type>(
                  F::kFieldId)),
          context.context());
    }
  }
};

}  // namespace internal

template <typename Message, typename FieldMetadataType, typename Value>
void WriteIntoTracedProto(
    TracedProto<Message> message,
    protozero::internal::FieldMetadataVariable<FieldMetadataType>,
    Value value) {
  static_assert(
      std::is_base_of<protozero::internal::FieldMetadataBase,
                      FieldMetadataType>::value,
      "Field name should be a protozero::internal::FieldMetadata<...>");
  static_assert(
      std::is_base_of<Message, typename FieldMetadataType::parent_type>::value,
      "Field's parent type should match the context.");

  internal::TypedProtoWriter<FieldMetadataType>::Write(
      std::move(message), std::forward<Value>(value));
}

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_
