/*
 * Copyright (C) 2025 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_DATAFRAME_IMPL_BIT_VECTOR_H_
#define SRC_TRACE_PROCESSOR_DATAFRAME_IMPL_BIT_VECTOR_H_

#include <cstddef>
#include <cstdint>
#include <utility>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/dataframe/impl/flex_vector.h"
#include "src/trace_processor/dataframe/impl/slab.h"

namespace perfetto::trace_processor::dataframe::impl {

// A space-efficient vector for storing and manipulating bit values.
//
// BitVector provides a memory-efficient alternative to vectors of boolean
// values, packing 64 boolean values into a single 64-bit word. This class
// offers efficient operations for common bit manipulation tasks including:
//
// - Setting, clearing, and testing individual bits
// - Efficient iteration over set/unset bits
// - Population counting within bit ranges
// - Filtering operations based on bit patterns
//
// Performance advantages over std::vector<bool> or other alternatives:
// - No branching in the hot path for most operations
// - Uses bitwise operations for maximum efficiency
// - Aligned storage for better memory access patterns
// - Specialized bit manipulation algorithms optimized for performance
//
// Usage example:
//   auto bits = BitVector::Alloc(128);  // Space for 128 bits
//   bits.push_back(true);               // Add a bit with value true
//   bits.set(5);                        // Set the bit at index 5 to true
//   bits.clear(10);                     // Set the bit at index 10 to false
//   bool is_set = bits.is_set(5);       // Check if a bit is set
struct BitVector {
 public:
  // Default constructor creates an empty bit vector.
  BitVector() = default;

  // Allocates a new BitVector with the specified capacity of bits.
  //
  // capacity: Capacity for how many bits to allocate storage for. Must be a
  //           power of two.
  // Returns an empty BitVector with which has the given capacity (i.e. the
  // ability to store `capacity` bits without allocating more storage).
  static BitVector CreateWithCapacity(size_t capacity) {
    PERFETTO_CHECK(internal::IsPowerOfTwo(capacity));
    return {FlexVector<uint64_t>::CreateWithCapacity(capacity / 64), 0};
  }

  // Adds a bit to the end of the vector.
  //
  // value: The boolean value to add to the end of the BitVector.
  PERFETTO_ALWAYS_INLINE void push_back(bool bit) {
    if (PERFETTO_UNLIKELY(size_ % 64 == 0)) {
      words_.push_back(0);
    }
    words_[size_ / 64] |= static_cast<uint64_t>(bit) << (size_ % 64);
    ++size_;
  }

  // Changes the value of a bit at the specified position.
  //
  // i: The index of the bit to change.
  // value: The new boolean value.
  PERFETTO_ALWAYS_INLINE void change(size_t i, bool bit) {
    PERFETTO_DCHECK(i < size_);
    uint32_t n = i % 64;
    words_[i / 64] =
        (words_[i / 64] & ~(1ul << n)) | (static_cast<uint64_t>(bit) << n);
  }

  // Changes the value of a bit that is known to be currently unset.
  // This is more efficient than change() when the current bit value is known to
  // be 0.
  //
  // i: The index of the bit to change.
  // value: The new boolean value.
  PERFETTO_ALWAYS_INLINE void change_assume_unset(size_t i, bool bit) {
    PERFETTO_DCHECK(i < size_);
    uint32_t n = i % 64;
    words_[i / 64] |= static_cast<uint64_t>(bit) << n;
  }

  // Sets the bit at the specified position to true.
  //
  // i: The index of the bit to set.
  PERFETTO_ALWAYS_INLINE void set(size_t i) {
    PERFETTO_DCHECK(i < size_);
    words_[i / 64] |= 1ul << (i % 64);
  }

  // Sets the bit at the specified position to false.
  //
  // i: The index of the bit to clear.
  PERFETTO_ALWAYS_INLINE void clear(size_t i) {
    PERFETTO_DCHECK(i < size_);
    words_[i / 64] &= ~(1ul << (i % 64));
  }

  // Checks if the bit at the specified position is set.
  //
  // i: The index of the bit to check.
  // Returns true if the bit is set, false otherwise.
  PERFETTO_ALWAYS_INLINE bool is_set(size_t i) const {
    PERFETTO_DCHECK(i < size_);
    return (words_[i / 64] >> (i % 64)) & 1;
  }

  // Counts how many bits are set in the same word up to a given position.
  //
  // i: The index position to check up to.
  // Returns the number of set bits in the same 64-bit word as the bit at
  // position i up to position in word (i % 64).
  PERFETTO_ALWAYS_INLINE size_t count_set_bits_until_in_word(size_t i) const {
    PERFETTO_DCHECK(i < size_);
    return static_cast<size_t>(
        PERFETTO_POPCOUNT(words_[i / 64] & ((1ul << (i % 64)) - 1)));
  }

  // Filters a sequence by keeping only elements whose bit is set (or not set).
  //
  // This function takes a source array and copies elements to a target array
  // only if the corresponding bit in the BitVector matches the desired state.
  //
  // invert: If true, copies elements where the bit is NOT set.
  // source_begin: Pointer to the start of the source array.
  // source_end: Pointer to the end of the source array.
  // target: Pointer to the target array where filtered items will be stored.
  // Returns a pointer to the end of the written data in the target array.
  template <bool invert = false>
  [[nodiscard]] PERFETTO_ALWAYS_INLINE uint32_t* PackLeft(
      const uint32_t* source_begin,
      const uint32_t* source_end,
      uint32_t* target) const {
    uint32_t* out = target;
    for (const uint32_t* s = source_begin; s != source_end; ++s) {
      bool res = (words_[*s / 64] >> (*s % 64)) & 1ul;
      if constexpr (invert) {
        res = !res;
      }
      *out = *s;
      out += res;
    }
    return out;
  }

  // Computes the prefix sum of set bits for each 64-bit word.
  //
  // This creates an array where each element contains the count of set bits
  // in all preceding 64-bit words, useful for various bit-manipulation
  // algorithms.
  //
  // Returns a Slab containing the prefix sum counts.
  PERFETTO_ALWAYS_INLINE Slab<uint32_t> PrefixPopcount() const {
    Slab<uint32_t> res = Slab<uint32_t>::Alloc((size_ + 63) / 64);
    uint32_t accum = 0;
    for (uint32_t i = 0; i < (size_ + 63) / 64; ++i) {
      res[i] = accum;
      accum += static_cast<uint32_t>(PERFETTO_POPCOUNT(words_[i]));
    }
    return res;
  }

  // Returns the number of bits in the vector.
  size_t size() const { return size_; }

 private:
  // Constructor used by Alloc.
  BitVector(FlexVector<uint64_t> data, size_t size)
      : words_(std::move(data)), size_(size) {}

  // The underlying storage as 64-bit words.
  FlexVector<uint64_t> words_;

  // Number of bits in the vector.
  size_t size_ = 0;
};

}  // namespace perfetto::trace_processor::dataframe::impl

#endif  // SRC_TRACE_PROCESSOR_DATAFRAME_IMPL_BIT_VECTOR_H_
