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

#include "perfetto/ext/base/byte_vector.h"

namespace perfetto {
namespace base {

ByteVector::ByteVector(const ByteVector& other) {
  buf_ = static_cast<uint8_t*>(malloc(other.capacity_));
  memcpy(buf_, other.buf_, other.size_);
  size_ = other.size_;
  capacity_ = other.capacity_;
}

void ByteVector::ResizeSlowpath(uint32_t new_size) {
  static constexpr size_t kGrowth = 16384;
  static_assert((kGrowth & (kGrowth - 1)) == 0, "must be a power of 2");
  uint32_t old_capacity = capacity_;
  // TODO force new address on debug builds to shake bugs.
  capacity_ = (new_size + kGrowth) & ~(kGrowth - 1);
  PERFETTO_CHECK(capacity_ >= new_size && capacity_ >= old_capacity);
  size_ = new_size;
  buf_ = static_cast<uint8_t*>(realloc(buf_, capacity_));
}

}  // namespace base
}  // namespace perfetto
