/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_TRACING_TRACED_VALUE_H_
#define INCLUDE_PERFETTO_TRACING_TRACED_VALUE_H_

#include "perfetto/base/compiler.h"
#include "perfetto/base/export.h"
#include "perfetto/tracing/traced_value_forward.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"

#include <type_traits>
#include <utility>

namespace perfetto {

class DebugAnnotation;

// *** NOTE ***
// This is work-in-progress and the examples below do not work yet.
//
//
// These classes provide a JSON-inspired way to write structed data into traces.
//
// Each TracedValue can be consumed exactly once to write a value into a trace
// using one of the Write* methods.
//
// Write* methods fall into two categories:
// - Primitive types (int, string, bool, double, etc): they just write the
//   provided value, consuming the TracedValue in the process.
// - Complex types (arrays and dicts): they consume the TracedValue and
//   return a corresponding scoped object (TracedArray or TracedDictionary).
//   This scope then can be used to write multiple items into the container:
//   TracedArray::AppendItem and TracedDictionary::AddItem return a new
//   TracedValue which then can be used to write an element of the
//   dictionary or array.
//
// To define how a custom class should be written into the trace, users should
// define one of the two following functions:
// - Foo::WriteIntoTrace(TracedValue) const
//   (preferred for code which depends on perfetto directly)
// - perfetto::TraceFormatTraits<T>::WriteIntoTrace(TracedValue, const T&);
//   (should be used if T is defined in a library which doesn't know anything
//   about tracing).
//
// After definiting a conversion method, the object can be used directly as a
// TRACE_EVENT argument:
//
// Foo foo;
// TRACE_EVENT("cat", "Event", "arg", foo);
//
// Examples:
//
// TRACE_EVENT("cat", "event", "params", [&](perfetto::TracedValue writer)
// {
//   auto dict = std::move(writer).WriteDictionary();
//   dict->Add("param1", param1);
//   dict->Add("param2", param2);
//   ...
//   dict->Add("paramN", paramN);
//
//   {
//     auto inner_array = dict->AddArray("inner");
//     inner_array->Append(value1);
//     inner_array->Append(value2);
//   }
// });
//
// template <class T>
// TraceFormatTraits<std::optional<T>>::WriteIntoTrace(
//    TracedValue writer, const std::optional<T>& value) {
//  if (!value) {
//    std::move(writer).WritePointer(nullptr);
//    return;
//  }
//  perfetto::Write(std::move(writer), *value);
// }
//
// template <class T>
// TraceFormatTraits<std::vector<T>>::WriteIntoTrace(
//    TracedValue writer, const std::array<T>& value) {
//  auto array = std::move(writer).WriteArray();
//  for (const auto& item: value) {
//    array_scope.Append(item);
//  }
// }
//
// class Foo {
//   void WriteIntoTrace(TracedValue writer) const {
//     auto dict = std::move(writer).WriteDictionary();
//     dict->Set("key", 42);
//     dict->Set("foo", "bar");
//     dict->Set("member", member_);
//   }
// }
class TracedArray;
class TracedDictionary;

class PERFETTO_EXPORT TracedValue {
 public:
  TracedValue(const TracedValue&) = delete;
  TracedValue& operator=(const TracedValue&) = delete;
  TracedValue& operator=(TracedValue&&) = delete;
#if !PERFETTO_DCHECK_IS_ON()
  TracedValue(TracedValue&&) = default;
  ~TracedValue() = default;
#else
  TracedValue(TracedValue&&);
  ~TracedValue();
#endif  // PERFETTO_DCHECK_IS_ON()

  void WriteInt64(int64_t value) &&;
  void WriteUInt64(uint64_t value) &&;
  void WriteDouble(double value) &&;
  void WriteBoolean(bool value) &&;
  void WriteString(const char*) &&;
  void WriteString(const char*, size_t len) &&;
  void WriteString(const std::string&) &&;
  void WritePointer(const void* value) &&;

  // Rules for writing nested dictionaries and arrays:
  // - Only one scope (TracedArray, TracedDictionary or TracedValue) can be
  // active at the same time. It's only allowed to call methods on the active
  // scope.
  // - When a scope creates a nested scope, the new scope becomes active.
  // - When a scope is destroyed, it's parent scope becomes active again.
  //
  // Typically users will have to create a scope only at the beginning of a
  // conversion function and this scope should be destroyed at the end of it.
  // TracedArray::Append and TracedDictionary::Add create, write and complete
  // inner scopes automatically.

  // Scope which allows multiple values to be appended.
  TracedArray WriteArray() && PERFETTO_WARN_UNUSED_RESULT;

  // Scope which allows multiple key-value pairs to be added.
  TracedDictionary WriteDictionary() && PERFETTO_WARN_UNUSED_RESULT;

  static TracedValue CreateForTest(protos::pbzero::DebugAnnotation*);

 private:
  friend class TracedArray;
  friend class TracedDictionary;

#if !PERFETTO_DCHECK_IS_ON()
  inline explicit TracedValue(protos::pbzero::DebugAnnotation* root_context)
      : root_context_(root_context) {}
  inline explicit TracedValue(
      protos::pbzero::DebugAnnotation::NestedValue* nested_context)
      : nested_context_(nested_context) {}
#else
  TracedValue(protos::pbzero::DebugAnnotation*, bool* parent_is_active);
  TracedValue(protos::pbzero::DebugAnnotation::NestedValue*,
              bool* parent_is_active);
  void Reset();
#endif  // PERFETTO_DCHECK_IS_ON()

  // Temporary support for perfetto::DebugAnnotation C++ class before it's going
  // to be replaced by TracedValue.
  // TODO(altimin): Convert v8 to use TracedValue directly and delete it.
  friend class DebugAnnotation;

  // Only one of them can be null.
  // TODO(altimin): replace DebugAnnotation with something that doesn't require
  // this duplication.
  protos::pbzero::DebugAnnotation* root_context_ = nullptr;
  protos::pbzero::DebugAnnotation::NestedValue* nested_context_ = nullptr;

#if PERFETTO_DCHECK_IS_ON()
  bool is_active_ = true;
  bool* const parent_is_active_ = nullptr;
#endif  // PERFETTO_DCHECK_IS_ON()
};

class TracedArray {
 public:
  TracedArray(const TracedArray&) = delete;
  TracedArray& operator=(const TracedArray&) = delete;
  TracedArray& operator=(TracedArray&&) = delete;
#if !PERFETTO_DCHECK_IS_ON()
  TracedArray(TracedArray&&) = default;
  ~TracedArray() { value_->Finalize(); }
#else
  TracedArray(TracedArray&&);
  ~TracedArray();
#endif  // PERFETTO_DCHECK_IS_ON()

  TracedValue AppendItem();

  template <class T>
  void Append(const T& value) {
    Write(AppendItem(), value);
  }

  TracedDictionary AppendDictionary() PERFETTO_WARN_UNUSED_RESULT;
  TracedArray AppendArray();

 private:
  friend class TracedValue;

#if !PERFETTO_DCHECK_IS_ON()
  inline explicit TracedArray(
      protos::pbzero::DebugAnnotation::NestedValue* value)
      : value_(value) {}
#else
  TracedArray(protos::pbzero::DebugAnnotation::NestedValue* value,
              bool* parent_is_active);
  void Reset();
#endif  // PERFETTO_DCHECK_IS_ON()

  protos::pbzero::DebugAnnotation::NestedValue* value_;

#if PERFETTO_DCHECK_IS_ON()
  bool is_active_ = true;
  bool* const parent_is_active_;
#endif  // PERFETTO_DCHECK_IS_ON()
};

class TracedDictionary {
 public:
  TracedDictionary(const TracedDictionary&) = delete;
  TracedDictionary& operator=(const TracedDictionary&) = delete;
  TracedDictionary& operator=(TracedDictionary&&) = delete;
#if !PERFETTO_DCHECK_IS_ON()
  TracedDictionary(TracedDictionary&&) = default;
  ~TracedDictionary() { value_->Finalize(); }
#else
  TracedDictionary(TracedDictionary&&);
  ~TracedDictionary();
#endif  // PERFETTO_DCHECK_IS_ON()

  TracedValue AddItem(const char* key);

  template <class T>
  void Add(const char* key, const T& value) {
    Write(AddItem(key), value);
  }

  TracedDictionary AddDictionary(const char* key);
  TracedArray AddArray(const char* key);

 private:
  friend class TracedValue;

#if !PERFETTO_DCHECK_IS_ON()
  inline explicit TracedDictionary(
      protos::pbzero::DebugAnnotation::NestedValue* value)
      : value_(value) {}
#else
  TracedDictionary(protos::pbzero::DebugAnnotation::NestedValue* value,
                   bool* parent_is_active);
  void Reset();
#endif  // PERFETTO_DCHECK_IS_ON()

  protos::pbzero::DebugAnnotation::NestedValue* value_;

#if PERFETTO_DCHECK_IS_ON()
  bool is_active_ = true;
  bool* const parent_is_active_;
#endif  // PERFETTO_DCHECK_IS_ON()
};

namespace internal {

// std::underlying_type can't be used with non-enum types, so we need this
// indirection.
template <typename T, bool = std::is_enum<T>::value>
struct safe_underlying_type {
  using type = typename std::underlying_type<T>::type;
};

template <typename T>
struct safe_underlying_type<T, false> {
  using type = T;
};

template <typename T>
struct inner_type {
  using type = typename std::remove_cv<
      typename std::remove_reference<typename std::decay<T>::type>::type>::type;
};

}  // namespace internal

template <class T>
void Write(TracedValue writer, T&& value) {
  TraceFormatTraits<typename internal::inner_type<T>::type>::WriteIntoTrace(
      std::move(writer), std::forward<T>(value));
}

// WriteIntoTrace implementations for primitive types.

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_integral<T>::value &&
                            !std::is_same<T, bool>::value &&
                            std::is_signed<T>::value>::type> {
  inline static void WriteIntoTrace(TracedValue writer, T value) {
    std::move(writer).WriteInt64(value);
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_integral<T>::value &&
                            !std::is_same<T, bool>::value &&
                            std::is_unsigned<T>::value>::type> {
  inline static void WriteIntoTrace(TracedValue writer, T value) {
    std::move(writer).WriteUInt64(value);
  }
};

template <>
struct TraceFormatTraits<bool> {
  inline static void WriteIntoTrace(TracedValue writer, bool value) {
    std::move(writer).WriteBoolean(value);
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_floating_point<T>::value>::type> {
  inline static void WriteIntoTrace(TracedValue writer, T value) {
    std::move(writer).WriteDouble(static_cast<double>(value));
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<
        std::is_enum<T>::value &&
        std::is_signed<
            typename internal::safe_underlying_type<T>::type>::value>::type> {
  inline static void WriteIntoTrace(TracedValue writer, T value) {
    std::move(writer).WriteInt64(static_cast<int64_t>(value));
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<
        std::is_enum<T>::value &&
        std::is_unsigned<
            typename internal::safe_underlying_type<T>::type>::value>::type> {
  inline static void WriteIntoTrace(TracedValue writer, T value) {
    std::move(writer).WriteUInt64(static_cast<uint64_t>(value));
  }
};

template <>
struct TraceFormatTraits<const char*> {
  inline static void WriteIntoTrace(TracedValue writer, const char* value) {
    std::move(writer).WriteString(value);
  }
};

template <>
struct TraceFormatTraits<std::string> {
  inline static void WriteIntoTrace(TracedValue writer,
                                    const std::string& value) {
    std::move(writer).WriteString(value);
  }
};

template <>
struct TraceFormatTraits<void*> {
  inline static void WriteIntoTrace(TracedValue writer, const void* value) {
    std::move(writer).WritePointer(value);
  }
};

template <class T>
struct TraceFormatTraits<std::unique_ptr<T>> {
  inline static void WriteIntoTrace(TracedValue writer,
                                    const std::unique_ptr<T>& value) {
    Write(std::move(writer), value.get());
  }
};

template <class T>
struct TraceFormatTraits<T*> {
  inline static void WriteIntoTrace(TracedValue writer, T* value) {
    if (!value) {
      std::move(writer).WritePointer(nullptr);
      return;
    }
    Write(std::move(writer), *value);
  }
};

template <>
struct TraceFormatTraits<nullptr_t> {
  inline static void WriteIntoTrace(TracedValue writer, nullptr_t) {
    std::move(writer).WritePointer(nullptr);
  }
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACED_VALUE_H_
