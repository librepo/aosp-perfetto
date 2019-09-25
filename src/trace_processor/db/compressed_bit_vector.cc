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

#include "src/trace_processor/db/compressed_bit_vector.h"

namespace perfetto {
namespace trace_processor {

CompressedBitVector::CompressedBitVector() = default;

CompressedBitVector::CompressedBitVector(uint32_t size, bool value)
    : CompressedBitVector(0, value ? size : 0, size) {}

CompressedBitVector::CompressedBitVector(uint32_t start_idx,
                                         uint32_t end_idx,
                                         uint32_t size)
    : start_idx_(start_idx), end_idx_(end_idx), size_(size) {
  PERFETTO_DCHECK(start_idx <= end_idx_);
  PERFETTO_DCHECK(end_idx_ <= size_);
}

CompressedBitVector::CompressedBitVector(BitVector bv)
    : compressed_(false), bv_(std::move(bv)) {}

}  // namespace trace_processor
}  // namespace perfetto
