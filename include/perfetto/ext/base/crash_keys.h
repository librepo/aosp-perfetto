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

#ifndef INCLUDE_PERFETTO_EXT_BASE_CRASH_KEYS_H_
#define INCLUDE_PERFETTO_EXT_BASE_CRASH_KEYS_H_

#include <stdint.h>
#include <string.h>

#include "perfetto/ext/base/string_view.h"

namespace perfetto {
namespace base {

// CrashKey instances must be long lived
class CrashKey {
 public:
  // |name| must be a long-lived string.
  explicit CrashKey(const char* name) : name_(name) {}
  CrashKey(const CrashKey&) = delete;
  CrashKey& operator=(const CrashKey&) = delete;
  enum class Type { kUnset = 0, kInt, kStr };

  void Clear() { type_ = Type::kUnset; }

  void Set(int64_t value) {
    type_ = Type::kInt;
    int_value_ = value;
  }

  void Set(StringView sv) {
    type_ = Type::kStr;
    size_t len = std::min(sv.size(), sizeof(str_value_) - 1);
    strncpy(str_value_, sv.data(), len);
    str_value_[len] = '\0';
  }

  size_t ToString(char* dst, size_t len);

 private:
  Type type_ = Type::kUnset;
  const char* const name_;
  int64_t int_value_ = 0;
  char str_value_[32];
};

void RegisterCrashKey(CrashKey*);
void UnregisterAllCrashKeysForTesting();

// Returns the number of chars written, without counting the \0.
size_t SerializeCrashKeys(char* dst, size_t len);

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_CRASH_KEYS_H_
