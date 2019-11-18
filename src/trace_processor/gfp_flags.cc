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

namespace perfetto {
namespace trace_processor {

namespace {

// Get the bitmask closest to the kernel version. For versions less than 3.4
// and greater than 4.14 this may end up being inaccurate.
const FlagArray* GetBitmaskVersion(std::tuple<int32_t, int32_t> version) {
  if (version < std::make_tuple(3, 10)) {
    return &v3_4;
  } else if (version >= std::make_tuple(3, 10) &&
             version < std::make_tuple(4, 4)) {
    return &v3_10;
  } else if (version >= std::make_tuple(4, 4) &&
             version < std::make_tuple(4, 14)) {
    return &v4_4;
  } else {  // version >= 4.14
    return &v4_14;
  }
}
}  // namespace

void WriteGfpFlag(uint64_t value,
                  std::tuple<uint32_t, uint32_t> version,
                  base::StringWriter* writer) {
  // On all kernel versions if this flag is not set return GFP_NOWAIT.
  if (value == 0)
    writer->AppendString("GFP_NOWAIT");

  std::string result;
  const FlagArray* bitmasks = GetBitmaskVersion(version);

  // Based on trace_print_flags_seq() in the kernel.
  size_t i = 0;
  while (bitmasks->at(i).flag_name != nullptr) {
    size_t current = i++;
    uint64_t mask = bitmasks->at(current).mask;
    const char* str = bitmasks->at(current).flag_name;

    if ((value & mask) != mask)
      continue;
    value &= ~mask;

    result += str;
    result += "|";
  }

  // Add any leftover flags.
  if (value) {
    writer->AppendString(result.c_str(), result.size());
    writer->AppendString("0x", 2);
    writer->AppendHexInt(value);
  } else {
    writer->AppendString(result.substr(0, result.size() - 1).c_str(),
                         result.size() - 1);
  }
}

}  // namespace trace_processor
}  // namespace perfetto
