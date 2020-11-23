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

#include "perfetto/protozero/cpp_message_obj.h"

#include "perfetto/protozero/field.h"

#include <memory>

namespace protozero {

CppMessageObj::~CppMessageObj() = default;

bool CppMessageObj::ParseFromScatteredArray(const ConstBytes* ranges,
                                            size_t num_ranges) {
  if (PERFETTO_LIKELY(num_ranges == 1))
    return ParseFromArray(ranges->data, ranges->size);
  size_t total_size = 0;
  for (size_t i = 0; i < num_ranges; i++) {
    total_size += ranges[i].size;
  }
  std::unique_ptr<uint8_t> stitched_data(new uint8_t[total_size]);
  uint8_t* write_ptr = stitched_data.get();
  for (size_t i = 0; i < num_ranges; i++) {
    memcpy(write_ptr, ranges[i].data, ranges[i].size);
    write_ptr += ranges[i].size;
  }
  return ParseFromArray(stitched_data.get(), total_size);
}

}  //  namespace protozero
