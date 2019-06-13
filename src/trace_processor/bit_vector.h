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

#ifndef SRC_TRACE_PROCESSOR_BIT_VECTOR_H_
#define SRC_TRACE_PROCESSOR_BIT_VECTOR_H_

#include <stdint.h>
#include <vector>

#include "perfetto/base/logging.h"

// A bitvector which compactly stores a vector of bools using a single bit
// for each bool.
class BitVector {
 public:
  BitVector(uint32_t count, bool value = false) : inner_(value, count) {}

  explicit BitVector(const BitVector&) = default;
  BitVector& operator=(const BitVector&) = delete;

  BitVector(BitVector&&) noexcept = default;
  BitVector& operator=(BitVector&&) = default;

  void Set(uint32_t idx, bool value) {
    PERFETTO_DCHECK(idx < Size());
    inner_[idx] = value;
  }

  bool IsSet(uint32_t idx) const {
    PERFETTO_DCHECK(idx < Size());
    return inner_[idx];
  }

  BitVector BatchIsSet(const BitVector& bv) const {
    PERFETTO_DCHECK(bv.Size() == Size());

    uint32_t offset = 0;
    BitVector picked(bv.SetBitsCount());
    for (uint32_t i = bv.NextSet(0); i < bv.Size(); i = bv.NextSet(i + 1)) {
      picked.Set(offset++, IsSet(i));
    }
    return picked;
  }

  uint32_t NextSet(uint32_t idx) const {
    PERFETTO_DCHECK(idx <= inner_.size());
    auto it = std::find(inner_.begin() + idx, inner_.end(), true);
    return static_cast<uint32_t>(std::distance(inner_.begin(), it));
  }

  uint32_t SetBitsCount() const {
    return std::count(inner_.begin(), inner_.end(), true);
  }

  BitVector UpdateSetBits(const BitVector& bv) const {
    PERFETTO_DCHECK(bv.Size() == SetBitsCount());

    uint32_t offset = 0;
    BitVector picked(Size(), false);
    for (uint32_t i = NextSet(0); i < Size(); i = NextSet(i + 1)) {
      picked.Set(i, bv.IsSet(offset++));
    }
    return picked;
  }

  uint32_t Size() const { return inner_.size(); }

 private:
  std::vector<bool> inner_;
};

#endif  // SRC_TRACE_PROCESSOR_BIT_VECTOR_H_
