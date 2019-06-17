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
#include <algorithm>
#include <vector>

#include "perfetto/base/logging.h"

// A bitvector which compactly stores a vector of bools using a single bit
// for each bool.
class BitVector {
 public:
  // Creates an empty bit vector.
  BitVector() {}

  // Creates a bit vector of size |count| with all bits set to the bool |value|.
  BitVector(uint32_t count, bool value = false) : inner_(count, value) {}

  // Make the copy constructor explicit to ensure that any use of it is
  // intentional.
  explicit BitVector(const BitVector&) = default;
  BitVector& operator=(const BitVector&) = delete;

  BitVector(BitVector&&) noexcept = default;
  BitVector& operator=(BitVector&&) = default;

  // Appends the bit with the specified |value| to the vector.
  void Append(bool value) { inner_.push_back(value); }

  // Set the bit at index |idx| to the boolean specified at |value|.
  void Set(uint32_t idx, bool value) {
    PERFETTO_DCHECK(idx < Size());
    inner_[idx] = value;
  }

  // Returns whether the bit set at index |idx|.
  bool IsSet(uint32_t idx) const {
    PERFETTO_DCHECK(idx < Size());
    return inner_[idx];
  }

  // Returns the index of the next set bit at or after the bit at |idx|.
  uint32_t NextSet(uint32_t idx) const {
    PERFETTO_DCHECK(idx <= inner_.size());
    auto it = std::find(inner_.begin() + idx, inner_.end(), true);
    return static_cast<uint32_t>(std::distance(inner_.begin(), it));
  }

  // Returns the size of the bit vector.
  uint32_t Size() const { return static_cast<uint32_t>(inner_.size()); }

  // Returns the number of set bits in this bit vector.
  uint32_t SetBitsCount() const {
    return static_cast<uint32_t>(
        std::count(inner_.begin(), inner_.end(), true));
  }

  // Updates the value of the set bits of this bitvector with the values of the
  // bits given by |bv|. In particular, |bv| should have one entry for each set
  // bit with bv[i] indicating the new value of the ith set bit of this.
  // For example, given the following bit vectors:
  // this (before):  0 1 1 1 0 0 1 1
  // bv           :    0 1 0     0 1
  // this (after) :  0 0 1 0 0 0 0 1
  // Note:
  //  * As a precondition, bv.Size() needs to equal this->SetBitsCount()
  void UpdateSetBits(const BitVector& bv) {
    PERFETTO_DCHECK(bv.Size() == SetBitsCount());

    uint32_t offset = 0;
    for (uint32_t i = NextSet(0); i < Size(); i = NextSet(i + 1)) {
      Set(i, bv.IsSet(offset++));
    }
  }

  // Returns a bitvector with the value of |this| at the index of each set bit
  // in |bv|. In particular, the returned vector will have one entry for each
  // set bit in |bv| with ret[i] indicating the value of the bv[index of the
  // ith set bit in bv].
  // For example, given the following bit vectors (with ret indicating the
  // returned bitvector):
  // this:  0 1 1 1 0 0 1 0
  // bv  :  1 0 1 0 0 1 1 0
  // ret :  0   1     0 1
  // Note:
  //  * As a precondition, bv.Size() needs to equal this->Size()
  //  * As a post condition, ret.Size() will be equal to bv.SetBits()
  BitVector BatchIsSet(const BitVector& bv) const {
    PERFETTO_DCHECK(bv.Size() == Size());

    uint32_t offset = 0;
    BitVector picked(bv.SetBitsCount());
    for (uint32_t i = bv.NextSet(0); i < bv.Size(); i = bv.NextSet(i + 1)) {
      picked.Set(offset++, IsSet(i));
    }
    return picked;
  }

 private:
  std::vector<bool> inner_;
};

#endif  // SRC_TRACE_PROCESSOR_BIT_VECTOR_H_
