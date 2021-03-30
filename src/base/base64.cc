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

#include "perfetto/ext/base/base64.h"

namespace perfetto {
namespace base {
namespace {
constexpr char kBase64Table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz0123456789+/";
}

// This function was adapated from:
// https://chromium.googlesource.com/deps/inspector_protocol/+/refs/heads/master/crdtp/json.cc
// Originally written in:
// https://chromium-review.googlesource.com/c/deps/inspector_protocol/+/1385307
std::string Base64Encode(const uint8_t* ptr, size_t size) {
  // The following three cases are based on the tables in the example
  // section in https://en.wikipedia.org/wiki/Base64. We process three
  // input bytes at a time, emitting 4 output bytes at a time.
  size_t ii = 0;

  // While possible, process three input bytes.
  std::string out;
  for (; ii + 3 <= size; ii += 3) {
    uint32_t twentyfour_bits =
        (uint32_t(ptr[ii]) << 16) | (uint32_t(ptr[ii + 1]) << 8) | ptr[ii + 2];
    out.push_back(kBase64Table[(twentyfour_bits >> 18)]);
    out.push_back(kBase64Table[(twentyfour_bits >> 12) & 0x3f]);
    out.push_back(kBase64Table[(twentyfour_bits >> 6) & 0x3f]);
    out.push_back(kBase64Table[twentyfour_bits & 0x3f]);
  }
  if (ii + 2 <= size) {  // Process two input bytes.
    uint32_t twentyfour_bits =
        (uint32_t(ptr[ii]) << 16) | (uint32_t(ptr[ii + 1]) << 8);
    out.push_back(kBase64Table[(twentyfour_bits >> 18)]);
    out.push_back(kBase64Table[(twentyfour_bits >> 12) & 0x3f]);
    out.push_back(kBase64Table[(twentyfour_bits >> 6) & 0x3f]);
    out.push_back('=');  // Emit padding.
    return out;
  }
  if (ii + 1 <= size) {  // Process a single input byte.
    uint32_t twentyfour_bits = (uint32_t(ptr[ii]) << 16);
    out.push_back(kBase64Table[(twentyfour_bits >> 18)]);
    out.push_back(kBase64Table[(twentyfour_bits >> 12) & 0x3f]);
    out.push_back('=');  // Emit padding.
    out.push_back('=');  // Emit padding.
  }
  return out;
}

}  // namespace base
}  // namespace perfetto
