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

#include <ostream>
#include <sstream>
#include <type_traits>
#include <utility>

namespace perfetto {

class DebugAnnotation;

// This class provides a JSON-inspired way to write structed data into traces.
// Each TraceValueWriter can be consumed exactly once to write a value into a
// trace using one of Write* methods.
//
// Write* methods fall into two categories:
// - Primitive types (int, string, bool, double, etc): they just write the
// provided
//   value, consuming TracedValueWriter in process.
// - Complex types (arrays and dicts): they consume TracedValueWriter and return
//   an corresponding scoped object (ArrayScope or DictionaryScope). This scope
//   then can be used to write multiple items into the container:
//   ArrayScope::AppendItem and DictionaryScope::AddItem return a new
//   TracedValueWriter which when can be used to write an element of the
//   dictionary or array.
//
// To define how a custom class should be written into the trace, users should
// define one of the two following functions:
// - Foo::WriteIntoTrace(TracedValueWriter) const
//   (preferred for code which depends on perfetto directly)
// - perfetto::TraceFormatTraits<T>::WriteIntoTrace(TracedValueWriter, const
// T&);
//   (should be used if you depend on the library which doesn't know anything
//   about tracing).
//
// Examples:
//
// TRACE_EVENT("cat", "event", "params", [&](perfetto::TracedValueWriter writer)
// {
//   auto dict = std::move(writer).WriteDictionary();
//   dict->Set("param1", param1);
//   dict->Set("param2", param2);
//   ...
//   dict->Set("paramN", paramN);
// });
//
// template <class T>
// TraceFormatTraits<std::optional<T>>::WriteIntoTrace(
//    TracedValueWriter writer, const std::optional<T>& value) {
//  if (!value) {
//    std::move(writer).WritePointer(nullptr);
//    return;
//  }
//  perfetto::Write(std::move(writer), *value);
// }
//
// template <class T>
// TraceFormatTraits<std::vector<T>>::WriteIntoTrace(
//    TracedValueWriter writer, const std::array<T>& value) {
//  auto array = std::move(writer).WriteArray();
//  for (const auto& item: value) {
//    array_scope.Append(item);
//  }
// }
//
// class Foo {
//   void WriteIntoTrace(TracedValueWriter writer) const {
//     auto dict = std::move(writer).WriteDictionary();
//     dict->Set("key", 42);
//     dict->Set("foo", "bar");
//     dict->Set("member", member_);
//   }
// }
//
// After definiting a conversion method, the object can be used directly as a
// TRACE_EVENT argument:
//
// Foo foo;
// TRACE_EVENT("cat", "Event", "arg", foo);
class PERFETTO_EXPORT TracedValueWriter {
 public:
  TracedValueWriter(const TracedValueWriter&) = delete;
  TracedValueWriter& operator=(const TracedValueWriter&) = delete;
  TracedValueWriter& operator=(TracedValueWriter&&) = delete;
#if !PERFETTO_DCHECK_IS_ON()
  TracedValueWriter(TracedValueWriter&&) = default;
  ~TracedValueWriter() = default;
#else
  TracedValueWriter(TracedValueWriter&&);
  ~TracedValueWriter();
#endif  // PERFETTO_DCHECK_IS_ON()

  void WriteInteger(int64_t value) &&;
  void WriteUnsignedInteger(uint64_t value) &&;
  void WriteDouble(double value) &&;
  void WriteBoolean(bool value) &&;
  void WriteString(const char*) &&;
  void WriteString(const char*, size_t len) &&;
  void WriteString(const std::string&) &&;
  void WritePointer(const void* value) &&;

  // Rules for writing nested dictionaries and arrays:
  // - Only one scope (ArrayScope, DictionaryScope or TracedValueWriter) can be
  // active at the same time. It's only allowed to call methods on the active
  // scope.
  // - When a scope creates a nested scope, the new scope becomes active.
  // - When a scope is destroyed, it's parent scope becomes active again.
  //
  // Typically users will have to create a scope only at the beginning of a
  // conversion function and this scope should be destroyed at the end of it.
  // ArrayScope::Append and DictionaryScope::Add create, write and complete
  // inner scopes automatically.

  // Scope which allows multiple values to be appended.
  class ArrayScope;
  ArrayScope WriteArray() && PERFETTO_WARN_UNUSED_RESULT;

  // Scope which allows multiple key-value pairs to be added.
  class DictionaryScope;
  DictionaryScope WriteDictionary() && PERFETTO_WARN_UNUSED_RESULT;

  class ArrayScope {
   public:
    ArrayScope(const ArrayScope&) = delete;
    ArrayScope& operator=(const ArrayScope&) = delete;
    ArrayScope& operator=(ArrayScope&&) = delete;
#if !PERFETTO_DCHECK_IS_ON()
    ArrayScope(ArrayScope&&) = default;
    ~ArrayScope() { value_->Finalize(); }
#else
    ArrayScope(ArrayScope&&);
    ~ArrayScope();
#endif  // PERFETTO_DCHECK_IS_ON()

    TracedValueWriter AppendItem();

    template <class T>
    void Append(const T& value) {
      Write(AppendItem(), value);
    }

    DictionaryScope AppendDictionary() PERFETTO_WARN_UNUSED_RESULT;
    ArrayScope AppendArray();

   private:
    friend class TracedValueWriter;

#if !PERFETTO_DCHECK_IS_ON()
    inline explicit ArrayScope(
        protos::pbzero::DebugAnnotation::NestedValue* value)
        : value_(value) {}
#else
    ArrayScope(protos::pbzero::DebugAnnotation::NestedValue* value,
               bool* parent_is_active);
    void Reset();
#endif  // PERFETTO_DCHECK_IS_ON()

    protos::pbzero::DebugAnnotation::NestedValue* value_;

#if PERFETTO_DCHECK_IS_ON()
    bool is_active_ = true;
    bool* const parent_is_active_;
#endif  // PERFETTO_DCHECK_IS_ON()
  };

  class DictionaryScope {
   public:
    DictionaryScope(const DictionaryScope&) = delete;
    DictionaryScope& operator=(const DictionaryScope&) = delete;
    DictionaryScope& operator=(DictionaryScope&&) = delete;
#if !PERFETTO_DCHECK_IS_ON()
    DictionaryScope(DictionaryScope&&) = default;
    ~DictionaryScope() { value_->Finalize(); }
#else
    DictionaryScope(DictionaryScope&&);
    ~DictionaryScope();
#endif  // PERFETTO_DCHECK_IS_ON()

    TracedValueWriter AddItem(const char* key);

    template <class T>
    void Add(const char* key, const T& value) {
      Write(AddItem(key), value);
    }

    DictionaryScope AddDictionary(const char* key);
    ArrayScope AddArray(const char* key);

   private:
    friend class TracedValueWriter;

#if !PERFETTO_DCHECK_IS_ON()
    inline explicit DictionaryScope(
        protos::pbzero::DebugAnnotation::NestedValue* value)
        : value_(value) {}
#else
    DictionaryScope(protos::pbzero::DebugAnnotation::NestedValue* value,
                    bool* parent_is_active);
    void Reset();
#endif  // PERFETTO_DCHECK_IS_ON()

    protos::pbzero::DebugAnnotation::NestedValue* value_;

#if PERFETTO_DCHECK_IS_ON()
    bool is_active_ = true;
    bool* const parent_is_active_;
#endif  // PERFETTO_DCHECK_IS_ON()
  };

  static TracedValueWriter CreateForTest(protos::pbzero::DebugAnnotation*);

 private:
#if !PERFETTO_DCHECK_IS_ON()
  inline explicit TracedValueWriter(
      protos::pbzero::DebugAnnotation* root_context)
      : root_context_(root_context) {}
  inline explicit TracedValueWriter(
      protos::pbzero::DebugAnnotation::NestedValue* nested_context)
      : nested_context_(nested_context) {}
#else
  TracedValueWriter(protos::pbzero::DebugAnnotation*, bool* parent_is_active);
  TracedValueWriter(protos::pbzero::DebugAnnotation::NestedValue*,
                    bool* parent_is_active);
  void Reset();
#endif  // PERFETTO_DCHECK_IS_ON()

  // Temporary support for perfetto::DebugAnnotation.
  // TODO(altimin): Convert v8 to use TracedValueWriter directly and delete it.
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
void Write(TracedValueWriter writer, T&& value) {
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
  inline static void WriteIntoTrace(TracedValueWriter writer, T value) {
    std::move(writer).WriteInteger(value);
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_integral<T>::value &&
                            !std::is_same<T, bool>::value &&
                            std::is_unsigned<T>::value>::type> {
  inline static void WriteIntoTrace(TracedValueWriter writer, T value) {
    std::move(writer).WriteUnsignedInteger(value);
  }
};

template <>
struct TraceFormatTraits<bool> {
  inline static void WriteIntoTrace(TracedValueWriter writer, bool value) {
    std::move(writer).WriteBoolean(value);
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_floating_point<T>::value>::type> {
  inline static void WriteIntoTrace(TracedValueWriter writer, T value) {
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
  inline static void WriteIntoTrace(TracedValueWriter writer, T value) {
    std::move(writer).WriteInteger(static_cast<int64_t>(value));
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<
        std::is_enum<T>::value &&
        std::is_unsigned<
            typename internal::safe_underlying_type<T>::type>::value>::type> {
  inline static void WriteIntoTrace(TracedValueWriter writer, T value) {
    std::move(writer).WriteUnsignedInteger(static_cast<uint64_t>(value));
  }
};

template <>
struct TraceFormatTraits<const char*> {
  inline static void WriteIntoTrace(TracedValueWriter writer,
                                    const char* value) {
    std::move(writer).WriteString(value);
  }
};

template <>
struct TraceFormatTraits<std::string> {
  inline static void WriteIntoTrace(TracedValueWriter writer,
                                    const std::string& value) {
    std::move(writer).WriteString(value);
  }
};

template <>
struct TraceFormatTraits<void*> {
  inline static void WriteIntoTrace(TracedValueWriter writer,
                                    const void* value) {
    std::move(writer).WritePointer(value);
  }
};

template <class T>
struct TraceFormatTraits<std::unique_ptr<T>> {
  inline static void WriteIntoTrace(TracedValueWriter writer,
                                    const std::unique_ptr<T>& value) {
    Write(std::move(writer), value.get());
  }
};

template <class T>
struct TraceFormatTraits<T*> {
  inline static void WriteIntoTrace(TracedValueWriter writer, T* value) {
    if (!value) {
      std::move(writer).WritePointer(nullptr);
      return;
    }
    Write(std::move(writer), *value);
  }
};

template <>
struct TraceFormatTraits<nullptr_t> {
  inline static void WriteIntoTrace(TracedValueWriter writer, nullptr_t) {
    std::move(writer).WritePointer(nullptr);
  }
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACED_VALUE_H_
