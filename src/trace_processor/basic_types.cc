/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "perfetto/trace_processor/basic_types.h"

#include "perfetto/ext/base/string_utils.h"

namespace perfetto {
namespace trace_processor {

std::string SqlValue::DebugString() {
  switch (type) {
    case Type::kNull:
      return "NULL";
    case Type::kLong:
      return std::to_string(long_value);
    case Type::kDouble:
      return std::to_string(double_value);
    case Type::kString:
      if (strlen(string_value) < 20) {
        return std::string(string_value);
      }
      return std::string(string_value, 20) + "...";
    case Type::kBytes:
      return base::StackString<64>("<%zu bytes>", bytes_count).ToStdString();
  }
}

}  // namespace trace_processor
}  // namespace perfetto
