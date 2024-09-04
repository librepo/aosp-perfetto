/*
 * Copyright (C) 2025 The Android Open Source Project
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

#ifndef SRC_PROTOVM_ERROR_HANDLING_H_
#define SRC_PROTOVM_ERROR_HANDLING_H_

#include <cstdarg>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"

namespace perfetto {
namespace protovm {

using Stacktrace = std::vector<std::string>;

void InitializeStacktrace();

void EnsureStacktraceIsInitialized();

std::unique_ptr<Stacktrace> GetStacktrace();

// overload for calls without message args
void LogStacktraceMessage(const char* file_name, int file_line);

void LogStacktraceMessage(const char* file_name,
                          int file_line,
                          const char* fmt,
                          ...) PERFETTO_PRINTF_FORMAT(3, 4);

#define PERFETTO_ABORT(fmt, ...)                                              \
  do {                                                                        \
    InitializeStacktrace();                                                   \
    LogStacktraceMessage(::perfetto::base::Basename(__FILE__), __LINE__, fmt, \
                         ##__VA_ARGS__);                                      \
    return Status::kAbort;                                                    \
  } while (0)

#define PERFETTO_RETURN(status, ...)                                       \
  do {                                                                     \
    if (status == Status::kAbort) {                                        \
      LogStacktraceMessage(::perfetto::base::Basename(__FILE__), __LINE__, \
                           ##__VA_ARGS__);                                 \
    }                                                                      \
    return status;                                                         \
  } while (0)

#define PERFETTO_RETURN_IF_STATUS_NOT_OK(status, ...)                      \
  do {                                                                     \
    if (status == Status::kAbort) {                                        \
      LogStacktraceMessage(::perfetto::base::Basename(__FILE__), __LINE__, \
                           ##__VA_ARGS__);                                 \
      return Status::kAbort;                                               \
    }                                                                      \
    if (status != Status::kOk) {                                           \
      return status;                                                       \
    }                                                                      \
  } while (0)

enum class Status : uint8_t {
  kOk,
  kError,

  // It causes an abort of the whole VM's program. Typically indicates a
  // fundamental issue with the program and requires developer's intervention.
  // It should be preceded by a PERFETTO_ELOG message explaining the issue so
  // that developers can take action accordingly.
  kAbort,
};

template <class T>
constexpr bool is_empty_class_v = std::is_class_v<T> && std::is_empty_v<T>;

template <class T, class Arg, class... Args>
static constexpr bool is_copy_or_move_ctor_arg_v =
    sizeof...(Args) == 0 && std::is_same_v<T, std::decay_t<Arg>>;

template <class T, class Enable = void>
struct Value;

// Template specialization for regular (non-empty) types
template <class T>
struct Value<T, std::enable_if_t<!is_empty_class_v<T>>> {
  template <class... Args>
  Value(Args&&... args) {
    new (storage) T{std::forward<Args>(args)...};
  }

  T& Get() { return *std::launder(reinterpret_cast<T*>(storage)); }

  const T& Get() const {
    return *std::launder(reinterpret_cast<const T*>(storage));
  }

  alignas(T) std::byte storage[sizeof(T)];
};

// Template specialization for empty base optimization
template <class T>
struct Value<T, std::enable_if_t<is_empty_class_v<T>>> : private T {
  template <class... Args>
  Value(Args&&... args) : T{std::forward<Args>(args)...} {}

  T& Get() { return *this; }

  const T& Get() const { return *this; }
};

template <class T, Status kStatusHoldingValue = Status::kOk>
class StatusOr : private Value<T> {
 public:
  // Intentionally implicit to allow idiomatic usage (return plain status to be
  // implicitly converted to StatusOr)
  StatusOr(Status status) : status_{status} {
    PERFETTO_DCHECK(status != kStatusHoldingValue);
  }

  // Intentionally implicit to allow idiomatic usage (return plain value to be
  // implicitly converted to StatusOr)
  template <
      class... Args,
      // sfinae to avoid clashing with copy/move constructors
      std::enable_if_t<!is_copy_or_move_ctor_arg_v<StatusOr, Args...>, int> = 0>
  StatusOr(Args&&... args)
      : Value<T>{std::forward<Args>(args)...}, status_{kStatusHoldingValue} {}

  const Status& status() const { return status_; }

  T& value() {
    PERFETTO_DCHECK(status() == kStatusHoldingValue);
    return this->Get();
  }

  const T& value() const { return const_cast<StatusOr*>(this)->Get(); }

  T& operator*() { return value(); }
  const T& operator*() const { return value(); }

  T* operator->() { return &value(); }
  const T* operator->() const { return &value(); }

  bool operator==(const StatusOr& other) const {
    if (status() != Status::kOk) {
      return status() == other.status();
    }
    return value() == other.value();
  }

  bool operator!=(const Status& other) const { return !(*this == other); }

 private:
  Status status_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_ERROR_HANDLING_H_
