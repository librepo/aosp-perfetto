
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

#ifndef SRC_TRACE_PROCESSOR_DB_COMPRESSED_BIT_VECTOR_H_
#define SRC_TRACE_PROCESSOR_DB_COMPRESSED_BIT_VECTOR_H_

#include "src/trace_processor/db/bit_vector.h"

namespace perfetto {
namespace trace_processor {

// A wrapper for a bitvector which optimizes for the common case where we have
// a range of rows which are all set.
//
// Note: this class should always be a drop-in replacement for BitVector.
//
// TODO(lalitm): currently the algorithms in this class are simplistic; they use
// bounds only if the whole bitvector can be represented using a single "true".
// Otherwise, they switch to using the BitVector straightaway.
//
// There is addtional room for optimization here by starting with a range which
// true/false, then containing the data in the bitvector followed by another
// true/false range. This situation occurs when we have a bounded filter on a
// sorted column (e.g. timestamp) followed by more complex conditions on the
// bounded range.
class CompressedBitVector {
 public:
  // Creates an empty bitvector.
  CompressedBitVector();

  // Creates a bitvector of size |size| with all bits set between |start_idx|
  // (inclusive) and |end_idx| (exclusive).
  explicit CompressedBitVector(uint32_t start_idx,
                               uint32_t end_idx,
                               uint32_t size);

  // Creates a bitvector of |count| size filled with |value|.
  CompressedBitVector(uint32_t size, bool value);

  // Enable moving bitvectors as they have no unmovable state.
  CompressedBitVector(CompressedBitVector&&) noexcept = default;
  CompressedBitVector& operator=(CompressedBitVector&&) = default;

  // Create a copy of the bitvector.
  CompressedBitVector Copy() const {
    return compressed_ ? CompressedBitVector(start_idx_, end_idx_, size_)
                       : CompressedBitVector(bv_.Copy());
  }

  // Returns the size of the bitvector.
  uint32_t size() const { return compressed_ ? size_ : bv_.size(); }

  // Returns whether the bit at |idx| is set.
  bool IsSet(uint32_t idx) const {
    if (compressed_) {
      PERFETTO_DCHECK(idx < size_);
      return start_idx_ <= idx && idx < end_idx_;
    } else {
      return bv_.IsSet(idx);
    }
  }

  // Returns the index of the next set bit at or after index |idx|.
  // If there is no other set bits, returns |size()|.
  uint32_t NextSet(uint32_t idx) const {
    if (compressed_) {
      PERFETTO_DCHECK(idx < size_);
      uint32_t search = std::max(start_idx_, idx);
      return search + 1 < end_idx_ ? search + 1 : size_;
    } else {
      return bv_.NextSet(idx);
    }
  }

  // Returns the number of set bits in the bitvector.
  uint32_t GetNumBitsSet() const {
    return compressed_ ? GetNumBitsSet(end_idx_) : bv_.GetNumBitsSet();
  }

  // Returns the number of set bits between the start of the bitvector
  // (inclusive) and the index |end| (exclusive).
  uint32_t GetNumBitsSet(uint32_t end) const {
    PERFETTO_DCHECK(end <= size_);
    if (compressed_) {
      return end <= start_idx_ ? 0 : std::min(end_idx_, end) - start_idx_;
    } else {
      return bv_.GetNumBitsSet(end);
    }
  }

  // Returns the index of the |n|th set bit.
  uint32_t IndexOfNthSet(uint32_t n) const {
    PERFETTO_DCHECK(n < GetNumBitsSet());
    return compressed_ ? start_idx_ + n : bv_.IndexOfNthSet(n);
  }

  // Sets the value at index |idx| to |value|.
  void Set(uint32_t idx, bool value) {
    // TODO(lalitm): we can maintain compression in more cases than this;
    // evaluate whether that is worth the complexity.
    if (!compressed_ || IsSet(idx) != value) {
      Uncompress();
      bv_.Set(idx, value);
    }
  }

  // Appends |value| to the bitvector.
  void Append(bool value) {
    if (compressed_) {
      Resize(size_ + 1, value);
    } else {
      bv_.Append(value);
    }
  }

  CompressedBitVector UpdateSetBits(const CompressedBitVector& selector) const {
    PERFETTO_DCHECK(GetNumBitsSet() == selector.size());

    // If no bits are set in the selector, we can just zero out the
    // whole bitvector.
    uint32_t selector_set = selector.GetNumBitsSet();
    if (selector_set == 0) {
      return CompressedBitVector(0, 0, size());
    }

    // If a single bit is set, get the index of that bit and zero out all other
    // bits apart from that single one.
    if (selector_set == 1) {
      uint32_t set_idx = selector.IndexOfNthSet(0);
      uint32_t index = IndexOfNthSet(set_idx);
      return CompressedBitVector(index, index + 1, size());
    }

    CompressedBitVector copy = Copy();
    copy.Uncompress();

    // We explicitly check whether selector is compressed or not because
    // benchmarks have shown that pulling the if out of the lambda significantly
    // improves performance when selector is uncompressed.
    if (selector.compressed_) {
      copy.bv_.UpdateSetBits(
          [&selector](uint32_t idx) { return selector.IsSet(idx); });
    } else {
      copy.bv_.UpdateSetBits(
          [&selector](uint32_t idx) { return selector.bv_.IsSet(idx); });
    }
    return copy;
  }

  // Resizes the BitVector to the given |size|.
  // Truncates the BitVector if |size| < |size()| or fills the new space with
  // |value| if |size| > |size()|. Calling this method is a noop if |size| ==
  // |size()|.
  void Resize(uint32_t new_size, bool value) {
    // Only maintain the compressed bitvector when we are adding a bunch of
    // trues to the end of a compressed trues vector.
    // We have this opimization as in a non-null column using a SparseVector,
    // we will hit this codepath on every append.
    // TODO(lalitm): we can maintain a compressed vector in more cases than
    // this; evaluate whether that is worth the complexity.
    if (compressed_ && new_size > size_ && size_ == end_idx_ && value) {
      end_idx_ = new_size;
      size_ = new_size;
    } else {
      Uncompress();
      bv_.Resize(new_size, value);
    }
  }

 private:
  explicit CompressedBitVector(BitVector bv);

  // Uncompress this compressed bitvector into a real BitVector.
  void Uncompress() {
    if (!compressed_)
      return;

    bv_ = BitVector(start_idx_, false);
    bv_.Resize(end_idx_, true);
    bv_.Resize(size_, false);

    compressed_ = false;
  }

  bool compressed_ = true;

  // Only used if |compressed_| == true.
  uint32_t start_idx_ = 0;
  uint32_t end_idx_ = 0;
  uint32_t size_ = 0;

  // Only used if |compressed_| == false.
  BitVector bv_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_COMPRESSED_BIT_VECTOR_H_
