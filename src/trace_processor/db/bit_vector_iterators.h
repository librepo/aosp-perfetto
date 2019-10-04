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

#ifndef SRC_TRACE_PROCESSOR_DB_BIT_VECTOR_ITERATORS_H_
#define SRC_TRACE_PROCESSOR_DB_BIT_VECTOR_ITERATORS_H_

#include "src/trace_processor/db/bit_vector.h"

namespace perfetto {
namespace trace_processor {
namespace bitvector_internal {

// Currently there are two types of iterator on BitVector:
// 1. SetBitsIterator - iterates through only the set bits.
// 2. AllBitsIterator - iterates through all bits (whether set or not).

// All iterators are placed in the following hierarchy:
// BaseIteratorStorage : this class stores all the information shared among
//   |                   iterators which does not depend on mutating the
//   |                   BitVector directly. It provides helper functions
//   |                   which mutate this state.
//   v
//   BaseIterator<bool>: this class provides a way for defining operations
//     |                 depending on the mutability of the iterator.
//     |                 Both BaseIterator<true> and BaseIterator<false>
//     |                 define the same functions but BaseIterator<true>
//     |                 are always noops (because it only has access to
//     |                 const BitVector*) and BaseIterator<false> actually
//     |                 modifies the BitVector (because it has access to
//     |                 BitVector*). All mutations of BitVector should happen
//     |                 only in BaseIterator<false>.
//     v
//     SetBitsIterator<bool>
//     AlLBitsIterator<bool>

// Forward declaration of the storage.
class BaseIteratorStorage;

// Forward declaration of the base class.
template <bool is_const>
class BaseIterator;

// Iterates through the set bits for this bitvector.
// is_const specifies whether the iterator allows mutable access to the
// bitvector to clear bits while iterating.
template <bool is_const>
class SetBitsIterator : public BaseIterator<is_const> {
 public:
  // Compute the const type of the pointer to the BitVector (i.e. const
  // BitVector vs BitVector) depending on the value of is_const.
  using BV = typename BaseIterator<is_const>::BV;

  // Creates a new SetBitsIterator from a BitVector.
  SetBitsIterator(BV* in_bv) : BaseIterator<is_const>(in_bv), bv_(in_bv) {
    set_bit_count_ = bv_->GetNumBitsSet();

    if (set_bit_count_ > 0) {
      // If the BitVector is non-empty, setup the internal state to refer to
      // details of the first word.
      this->ReadWord();
      UpdateWordSetBitCount();
      UpdateBlockSetBitCount();

      // Then find the next set bit in the bitvector.
      FindNextSetBit();
    }
  }

  // Increments the iterator to point to the next set bit in the bitvector.
  void Next() {
    if (++set_bit_index_ >= set_bit_count_)
      return;

    // Increment the index to point to the next bit in the bitvector and then
    // try and find the next set bit.
    this->IncrementBitIndex();
    FindNextSetBit();
  }

  // Returns whether this iterator is valid.
  operator bool() const { return set_bit_index_ < set_bit_count_; }

  // Returns the set bit index of the iterator (i.e. how many times this
  // iterator has been incremented.)
  uint32_t SetBitIndex() const { return set_bit_index_; }

  // There are three additional functions of interest which are inherited from
  // the parent classes:

  // Clears the currrent bit the iterator points to.
  // Note: Only defined for !is_const iterators.
  // void Clear() (found in BaseIterator<false>)

  // Returns whether the current bit is set.
  // bool IsSet() (found in BaseIteratorStorage)

  // Returns the index of the current bit in the bitvector.
  // uint32_t Index() (found in BaseIteratorStorage)

 private:
  // Finds the next set bit in the bitvector.
  void FindNextSetBit() {
    // Check if the current word has another set bit.
    if (set_bit_index_ >= set_bit_count_to_end_of_word_) {
      // We're done with the current word and we may have changed it (if this
      // iterator is !is_const). Flush this to the bitvector.
      // Note: this is a noop if !is_const.
      this->FlushCurrentWord();

      // Try and find the next block which has a set bit.
      while (set_bit_index_ >= set_bit_count_to_end_of_block_) {
        // We're done with the current block so if there is any count change,
        // we need to flush this to the bitvector.
        // Note: this is a noop if !is_const.
        this->FlushCountChangeForBlock();
        this->IncrementBlockIndex();

        UpdateBlockSetBitCount();
        UpdateWordSetBitCount();
      }

      // Now try and find a word which has a set bit inside the block.
      while (set_bit_index_ >= set_bit_count_to_end_of_word_) {
        this->IncrementWordIndex();
        UpdateWordSetBitCount();
      }

      // Update the index to match the current block and word.
      this->AlignIndexToWordBoundary();

      // Updates the internal state with the current word.
      this->ReadWord();
    }

    // The current word has a set bit; iterate through all the bits
    // and find the first set one.
    // Note: for performance reasons, we use i = 0 -> kBits to encourage
    // the compiler to unroll the loop. In reality, we will only be
    // looking from index % 64 -> kBits.
    for (uint32_t i = 0; i < BitVector::BitWord::kBits; ++i) {
      if (this->IsSet())
        return;
      this->IncrementBitIndex();
    }
    PERFETTO_FATAL("Could not find set bit when we expected to find one");
  }

  // Updates the set count to the end of the current word.
  void UpdateWordSetBitCount() {
    PERFETTO_DCHECK(this->word_idx() < BitVector::Block::kWords);

    const auto& block = bv_->blocks_[this->block_idx()];
    const auto& word = block.words()[this->word_idx()];

    // We get away with just incrementing here rather than doing
    // anything fancy because while the iterator may skip words,
    // it will only do so if the count would have been zero anyway.
    set_bit_count_to_end_of_word_ += word.GetNumBitsSet();
  }

  // Updates the set count to the end of the current block.
  void UpdateBlockSetBitCount() {
    PERFETTO_DCHECK(this->block_idx() < bv_->blocks_.size());

    bool is_last = this->block_idx() == bv_->blocks_.size() - 1;
    set_bit_count_to_end_of_block_ =
        is_last ? set_bit_count_ : bv_->counts_[this->block_idx() + 1];
  }

  uint32_t set_bit_index_ = 0;
  uint32_t set_bit_count_ = 0;

  uint32_t set_bit_count_to_end_of_block_ = 0;
  uint32_t set_bit_count_to_end_of_word_ = 0;

  const BitVector* bv_ = nullptr;
};

// Iterates through all the bits for this bitvector.
// is_const specifies whether the iterator allows mutable access to the
// bitvector to clear bits while iterating.
template <bool is_const>
class AllBitsIterator : public BaseIterator<is_const> {
 public:
  // Compute the const type of the pointer to the BitVector (i.e. const
  // BitVector vs BitVector) depending on the value of is_const.
  using BV = typename BaseIterator<is_const>::BV;

  // Creates a new AllBitsIterator from a BitVector.
  AllBitsIterator(BV* bv) : BaseIterator<is_const>(bv) {
    size_ = bv->size();

    if (size_ > 0) {
      // Setup the internal state to point to the current word.
      this->ReadWord();
    }
  }

  // Increments the iterator to point to the next bit in the bitvector.
  void Next() {
    this->IncrementBitIndex();

    // If we're either finished the bitvector or we're not on a word
    // boundary, then we're done.
    if (this->Index() >= size_ || this->Index() % 64 != 0)
      return;

    // We're done with the current word and we may have changed it (if this
    // iterator is !is_const). Flush this to the bitvector.
    // Note: this is a noop if !is_const.
    this->FlushCurrentWord();
    this->IncrementWordIndex();

    // Check if we're done with the block as well.
    if (this->word_idx() >= BitVector::Block::kWords) {
      // We're done with the current block so if there is any count change,
      // we need to flush this to the bitvector.
      // Note: this is a noop if !is_const.
      this->FlushCountChangeForBlock();
      this->IncrementBlockIndex();
    }

    // Setup the internal state to point to the new word.
    this->ReadWord();
  }

  // Returns whether this iterator is valid.
  operator bool() const { return this->Index() < size_; }

  // There are three additional functions of interest which are inherited from
  // the parent classes:

  // Clears the currrent bit the iterator points to.
  // Note: Only defined for !is_const iterators.
  // void Clear() (found in BaseIterator<false>)

  // Returns whether the current bit is set.
  // bool IsSet() (found in BaseIteratorStorage)

  // Returns the index of the current bit in the bitvector.
  // uint32_t Index() (found in BaseIteratorStorage)

 private:
  uint32_t size_ = 0;
};

// Base class storing all the variables and exposing helper functions for
// iterators on BitVector.
class BaseIteratorStorage {
 public:
  // Returns whether the current bit is set.
  bool IsSet() const {
    PERFETTO_DCHECK(current_bit_mask_ != 0);
    return word_ & current_bit_mask_;
  }

  // Returns the index of the current bit in the bitvector.
  uint32_t Index() const {
    PERFETTO_DCHECK(current_bit_mask_ != 0);
    return index_;
  }

 protected:
  BaseIteratorStorage(const BitVector* bv);

  // Updates the indices to point to the next bit.
  void IncrementBitIndex() {
    ++index_;
    current_bit_mask_ <<= 1ull;
  }

  // Updates the indicies to point to the next word.
  void IncrementWordIndex() { ++word_idx_; }

  // Updates the indicies to point to the next block.
  void IncrementBlockIndex() {
    ++block_idx_;
    word_idx_ = 0;
  }

  // Read the word at the current index from the bitvector.
  void ReadWord() {
    const auto& block = bv_->blocks_[block_idx_];
    original_word_ = block.words()[word_idx_].raw_word();

    word_ = original_word_;
    current_bit_mask_ = 1ull;
  }

  // Updates the index to point to the first bit of the current block and word.
  void AlignIndexToWordBoundary() {
    index_ = BitVector::AddressToIndex({block_idx_, {word_idx_, 0ull}});
  }

  // Clears the current bit without making any checks about whehter
  // the bit is set.
  // Note: this function should not be called without knowing whether
  // the bit is set.
  void UncheckedClear() {
    PERFETTO_DCHECK(IsSet());

    word_ &= ~current_bit_mask_;
    --cumulative_diff_in_count_;
  }

  // Returns the current block index.
  uint32_t block_idx() const { return block_idx_; }

  // Returns the current word index.
  uint16_t word_idx() const { return word_idx_; }

 private:
  friend class BaseIterator<false>;

  uint32_t block_idx_ = 0;
  uint16_t word_idx_ = 0;
  uint32_t index_ = 0;

  uint64_t original_word_ = 0;
  uint64_t word_ = 0;
  uint64_t current_bit_mask_ = 0;

  int32_t cumulative_diff_in_count_ = 0;

  const BitVector* bv_ = nullptr;
};

// Base iterator class for const BitVector iterators.
template <>
class BaseIterator<true> : public BaseIteratorStorage {
 protected:
  using BV = const BitVector;

  BaseIterator(const BitVector* bv) : BaseIteratorStorage(bv) {}

  // All operations in this class are noops because they are
  // mutation operations but we don't have access to non-const
  // BitVector*.
  void FlushCountChangeForBlock() {}
  void FlushCurrentWord() {}
};

// Base iterator class for non-const BitVector iterators.
template <>
class BaseIterator<false> : public BaseIteratorStorage {
 public:
  // Clears the current bit pointed to by the iterator.
  void Clear() {
    if (this->IsSet()) {
      this->UncheckedClear();
    }
  }

 protected:
  using BV = BitVector;

  // Creates a new BaseIterator given a BitVector.
  BaseIterator(BitVector* bv) : BaseIteratorStorage(bv), bv_(bv) {}
  ~BaseIterator() {
    // We need to flush the last word because it will not be updated
    // on a call to Next().
    // TODO(lalitm): this is RAII but also feels a bit implicit. Maybe
    // add an explicit Flush method?
    FlushCurrentWord();
  }

  // Allow iterators to be movable.
  BaseIterator(BaseIterator&&) = default;
  BaseIterator& operator=(BaseIterator&&) = default;

  // Flushes the current count differenct to the bitvector.
  void FlushCountChangeForBlock() {
    int32_t old_count = static_cast<int32_t>(bv_->counts_[block_idx() + 1]);
    uint32_t new_count =
        static_cast<uint32_t>(old_count + cumulative_diff_in_count_);
    bv_->counts_[block_idx() + 1] = new_count;
  }

  // Flushes the current word to the bitvector.
  void FlushCurrentWord() {
    if (original_word_ != word_) {
      auto& block = bv_->blocks_[block_idx()];
      auto& words = *block.mutable_words();
      words[word_idx()].set_raw_word(word_);
    }
  }

 private:
  // Don't allow iterators to be copyable as multiple ones will try and
  // flush the same word.
  BaseIterator(const BaseIterator&) = delete;
  BaseIterator& operator=(const BaseIterator&) = delete;

  BitVector* bv_ = nullptr;
};
}  // namespace bitvector_internal
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_DB_BIT_VECTOR_ITERATORS_H_
