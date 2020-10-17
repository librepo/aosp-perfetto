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

#ifndef INCLUDE_PERFETTO_TRACING_OUTPUT_CONTEXT_H_
#define INCLUDE_PERFETTO_TRACING_OUTPUT_CONTEXT_H_

#include "perfetto/base/compiler.h"
#include "perfetto/base/export.h"
#include "perfetto/base/template_util.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"

#include <ostream>
#include <sstream>

namespace perfetto {

class OutputContext;
class DebugAnnotation;

// Main method for writing arbitrary value into the provided trace context.
// Leverages the following ways to convert a value into proto-friendly format:
// - TraceFormatTraits<T>::Convert(T, OutputContext)
// - T::ConvertToTraceFormat(OutputContext)
// - Same, but for pointers.
// - std::ostream operator<<(T).
template <class T>
void Write(T&&, OutputContext context);

// Main entry-point for defining custom converters of a given type in proto.
template <typename T, class = void>
struct TraceFormatTraits;

// Type-safe helper to fill DebugAnnotation protos in a user-friendly way.
// Allows easy composition of user-defined types.
// - Foo::ConvertToTraceFormat(OutputContext) const
// - perfetto::TraceFormatTraits<T>::Convert(T value, OutputContext);
//
// Examples:
//
// template <class T>
// TraceFormatTraits<std::optional<T>>::Convert(
//    const std::optional<T>& value, OutputContext context) {
//  if (!value) {
//    std::move(context).WritePointer(nullptr);
//    return;
//  }
//  perfetto::Write(*value, std::move(context));
// }
//
// template <class T>
// TraceFormatTraits<std::vector<T>>::Convert(
//    const std::array<T>& value, OutputContext context) {
//  auto array = std::move(context).WriteArray();
//  for (const auto& item: value) {
//    array_scope.Append(item);
//  }
// }
//
// class Foo {
//   void ConvertToTraceFormat(OutputContext context) const {
//     auto dict = std::move(context).WriteDictionary();
//     dict->Set("key", 42);
//     dict->Set("foo", "bar");
//     dict->Set("member", member_);
//   }
// }
//
// After definiting a conversion method, the object can be used directly as a
// TRACE_EVENT argument: Foo foo; TRACE_EVENT("cat", "Event", "arg", foo);
class PERFETTO_EXPORT OutputContext {
 public:
  OutputContext(const OutputContext&) = delete;
  OutputContext& operator=(const OutputContext&) = delete;
  OutputContext& operator=(OutputContext&&) = delete;
#if !PERFETTO_DCHECK_IS_ON()
  OutputContext(OutputContext&&) = default;
  ~OutputContext() = default;
#else
  OutputContext(OutputContext&&);
  ~OutputContext();
#endif  // PERFETTO_DCHECK_IS_ON()

  void WriteInteger(int64_t value) &&;
  void WriteUnsignedInteger(uint64_t value) &&;
  void WriteDouble(double value) &&;
  void WriteBoolean(bool value) &&;
  void WriteString(const char*) &&;
  void WriteString(const std::string&) &&;
  void WritePointer(const void* value) &&;

  // Rules for writing nested dictionaries and arrays:
  // - Only one scope (ArrayScope, DictionaryScope or OutputContext) can be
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

    OutputContext AppendItem();

    template <class T>
    void Append(const T& value) {
      Write(value, AppendItem());
    }

    DictionaryScope AppendDictionary() PERFETTO_WARN_UNUSED_RESULT;
    ArrayScope AppendArray();

   private:
    friend class OutputContext;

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

    OutputContext AddItem(const char* key);

    template <class T>
    void Add(const char* key, const T& value) {
      Write(value, AddItem(key));
    }

    DictionaryScope AddDictionary(const char* key);
    ArrayScope AddArray(const char* key);

    DictionaryScope AddDictionary(const std::string& key);
    ArrayScope AddArray(const std::string& key);

   private:
    friend class OutputContext;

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

  static OutputContext CreateForTest(protos::pbzero::DebugAnnotation*);

 private:
#if !PERFETTO_DCHECK_IS_ON()
  inline explicit OutputContext(protos::pbzero::DebugAnnotation* root_context)
      : root_context_(root_context) {}
  inline explicit OutputContext(
      protos::pbzero::DebugAnnotation::NestedValue* nested_context)
      : nested_context_(nested_context) {}
#else
  OutputContext(protos::pbzero::DebugAnnotation*, bool* parent_is_active);
  OutputContext(protos::pbzero::DebugAnnotation::NestedValue*,
                bool* parent_is_active);
  void Reset();
#endif  // PERFETTO_DCHECK_IS_ON()

  // Temporary support for perfetto::DebugAnnotation.
  // TODO(altimin): Convert v8 to use OutputContext directly and delete it.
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

template <class T>
struct HasWriteSupport;

namespace internal {

// SFINAE helpers for finding a right overload to convert a given class to
// trace-friendly form.

constexpr int kMaxWriteImplPriority = 5;

// If T has ConvertToTraceFormat member function, call it.
template <typename T>
decltype(std::declval<T>().ConvertToTraceFormat(std::declval<OutputContext>()),
         void())
WriteImpl(base::priority_tag<5>, T&& value, OutputContext context) {
  value.ConvertToTraceFormat(std::move(context));
}

// If base::trace_event::TraceFormatTraits::ConvertToTraceFormat(const T&,
// OutputContext) is available, use it.
template <typename T>
decltype(TraceFormatTraits<base::remove_cvref_t<base::decay_t<T>>>::Convert(
             std::declval<T>(),
             std::declval<OutputContext>()),
         void())
WriteImpl(base::priority_tag<4>, T&& value, OutputContext context) {
  TraceFormatTraits<base::remove_cvref_t<base::decay_t<T>>>::Convert(
      std::forward<T>(value), std::move(context));
}

// If T has operator(), which takes OutputContext, use it.
// Very useful for lambda resolutions.
template <typename T>
decltype(std::declval<T>()(std::declval<OutputContext>()), void())
WriteImpl(base::priority_tag<3>, T&& value, OutputContext context) {
  std::forward<T>(value)(std::move(context));
}

// If T is a container with tracing support, use it.
template <typename T>
typename std::enable_if<HasWriteSupport<base::remove_cvref_t<
    base::decay_t<decltype(*std::begin(std::declval<T>()))>>>::value>::type
WriteImpl(base::priority_tag<2>, const T& value, OutputContext context) {
  auto array = std::move(context).WriteArray();
  for (const auto& item : value) {
    array.Append(item);
  }
}

// Use |T::operator<<| if applicable.
template <typename T>
decltype(operator<<(std::declval<std::ostream&>(), std::declval<T>()), void())
WriteImpl(base::priority_tag<1>, T&& value, OutputContext context) {
  std::stringstream ss;
  ss << value;
  std::move(context).WriteString(ss.str());
}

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

}  // namespace internal

template <class T>
void Write(T&& value, OutputContext context) {
  internal::WriteImpl(base::priority_tag<internal::kMaxWriteImplPriority>(),
                      std::forward<T>(value), std::move(context));
}

// Helper class to determine whether a given type can be emitted converted to
// trace format.
template <class T>
struct HasWriteSupport {
 private:
  struct Yes {};
  struct No {};

  template <typename V>
  static Yes check(
      decltype(Write(std::declval<V>(), std::declval<OutputContext>()), int()));
  template <typename V>
  static No check(char);

 public:
  static constexpr bool value = std::is_same<Yes, decltype(check<T>(0))>::value;
};

// ConvertToTraceFormat implementations for primitive types.

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_integral<T>::value &&
                            !std::is_same<T, bool>::value &&
                            std::is_signed<T>::value>::type> {
  inline static void Convert(T value, OutputContext context) {
    std::move(context).WriteInteger(value);
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_integral<T>::value &&
                            !std::is_same<T, bool>::value &&
                            std::is_unsigned<T>::value>::type> {
  inline static void Convert(T value, OutputContext context) {
    std::move(context).WriteUnsignedInteger(value);
  }
};

template <>
struct TraceFormatTraits<bool> {
  inline static void Convert(bool value, OutputContext context) {
    std::move(context).WriteBoolean(value);
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<std::is_floating_point<T>::value>::type> {
  inline static void Convert(T value, OutputContext context) {
    std::move(context).WriteDouble(static_cast<double>(value));
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<
        std::is_enum<T>::value &&
        std::is_signed<
            typename internal::safe_underlying_type<T>::type>::value>::type> {
  inline static void Convert(T value, OutputContext context) {
    std::move(context).WriteInteger(value);
  }
};

template <class T>
struct TraceFormatTraits<
    T,
    typename std::enable_if<
        std::is_enum<T>::value &&
        std::is_unsigned<
            typename internal::safe_underlying_type<T>::type>::value>::type> {
  inline static void Convert(T value, OutputContext context) {
    std::move(context).WriteUnsignedInteger(value);
  }
};

template <>
struct TraceFormatTraits<const char*> {
  inline static void Convert(const char* value, OutputContext context) {
    std::move(context).WriteString(value);
  }
};

template <>
struct TraceFormatTraits<std::string> {
  inline static void Convert(const std::string& value, OutputContext context) {
    std::move(context).WriteString(value);
  }
};

template <>
struct TraceFormatTraits<void*> {
  inline static void Convert(const void* value, OutputContext context) {
    std::move(context).WritePointer(value);
  }
};

template <class T>
struct TraceFormatTraits<std::unique_ptr<T>> {
  inline static void Convert(const std::unique_ptr<T>& value,
                             OutputContext context) {
    Write(value.get(), std::move(context));
  }
};

template <class T>
struct TraceFormatTraits<T*,
                         typename std::enable_if<HasWriteSupport<
                             base::remove_cvref_t<T>>::value>::type> {
  inline static void Convert(T* value, OutputContext context) {
    if (!value) {
      std::move(context).WritePointer(nullptr);
      return;
    }
    Write(*value, std::move(context));
  }
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_OUTPUT_CONTEXT_H_
