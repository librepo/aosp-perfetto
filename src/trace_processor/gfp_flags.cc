/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/trace_processor/gfp_flags.h"
#include <iomanip>
#include <sstream>

namespace perfetto {
namespace trace_processor {

std::string PrintGfpFlag(uint64_t value,
                         int32_t major_version,
                         int32_t minor_version) {
  std::string result;
  const std::array<Flag, 36>* bitmasks = nullptr;
  size_t real_length = 36;
  if (value == 0)
    return "GFP_NOWAIT";
  if ((major_version == 3 && minor_version < 10) || minor_version < 3) {
    bitmasks = &v3_4;
    real_length = 27;
  } else if ((major_version == 3 && minor_version >= 10) ||
             (major_version == 4 && minor_version < 4)) {
    bitmasks = &v3_10;
    real_length = 29;
  } else if ((major_version == 4 && minor_version >= 4 && minor_version < 14)) {
    bitmasks = &v4_4;
    real_length = 29;
  } else if ((major_version == 4 && minor_version >= 14)) {
    bitmasks = &v4_14;
  } else {
    return result;
  }

  // Based on trace_print_flags_seq() in the kernel.
  bool first = true;
  for (size_t i = 0; i < real_length; i++) {
    uint64_t mask = bitmasks->at(i).mask;
    const char* str = bitmasks->at(i).flag_name;

    if ((value & mask) != mask)
      continue;
    value &= ~mask;
    if (!first) {
      result += "|";
    } else {
      first = false;
    }
    result += str;
  }

  // Check for leftover flags.
  if (value) {
    result += "|";
    std::stringstream extra;
    extra << "0x" << std::hex << value;
    result += extra.str();
  }

  return result;
}

}  // namespace trace_processor
}  // namespace perfetto
