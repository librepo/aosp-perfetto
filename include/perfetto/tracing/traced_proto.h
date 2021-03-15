#ifndef INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_
#define INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_

#include "perfetto/base/template_util.h"
#include "perfetto/protozero/field_message_writer.h"

namespace perfetto {

template <class T>
class TracedProto {
 public:
  static TracedProto FromProto(T* event) { return TracedProto(event); }

  TracedProto(const TracedProto&) = delete;
  TracedProto& operator=(const TracedProto&) = delete;
  TracedProto& operator=(TracedProto&&) = delete;
  TracedProto(TracedProto&&) = default;
  ~TracedProto() = default;

  T* operator->() const { return event_; }

  T* event() { return event_; }
  const T* event() const { return event_; }

 private:
  TracedProto(T* event) : event_(event) {}

  T* const event_;
};

// Passing template arguments directly to the function (e.g. foo<void>()) isn't
// supported until C++20, so we have to use a struct here.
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
    value.WriteIntoTracedProto(TracedProto<typename F::kType>::FromProto(
        context->template BeginNestedMessage<typename F::kType>(F::kFieldId)));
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
      value.WriteIntoTracedProto(TracedProto<typename F::kType>::FromProto(
          context->template BeginNestedMessage<typename F::kType>(
              F::kFieldId)));
    }
  }
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACED_PROTO_H_
