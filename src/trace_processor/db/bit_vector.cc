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

#include "src/trace_processor/db/bit_vector.h"

namespace perfetto {
namespace trace_processor {

BitVector::BitVector(uint32_t count, bool value) {
  Resize(count, value);
}

BitVector BitVector::Copy() const {
  BitVector bv;
  bv.inner_ = inner_;
  bv.size_ = size_;
  return bv;
}

}  // namespace trace_processor
}  // namespace perfetto
