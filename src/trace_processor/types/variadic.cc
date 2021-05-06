#/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "src/trace_processor/types/variadic.h"

#include <iostream>

namespace perfetto {
namespace trace_processor {

constexpr const char* Variadic::kTypeNames[];

std::ostream& operator<<(std::ostream& os, Variadic v) {
  switch (v.type) {
    case Variadic::kInt:
      os << "int=" << v.int_value;
      return os;
    case Variadic::kUint:
      os << "uint=" << v.uint_value;
      return os;
    case Variadic::kString:
      os << "str=" << v.string_value.raw_id();
      return os;
    case Variadic::kReal:
      os << "real=" << v.real_value;
      return os;
    case Variadic::kPointer:
      os << "ptr=" << v.pointer_value;
      return os;
    case Variadic::kBool:
      os << "bool=" << v.bool_value;
      return os;
    case Variadic::kJson:
      os << "json=" << v.json_value.raw_id();
      return os;
  }
}

}  // namespace trace_processor
}  // namespace perfetto
