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

#include "src/trace_processor/db/bit_vector_iterators.h"

namespace perfetto {
namespace trace_processor {
namespace internal {

BaseIterator::BaseIterator(BitVector* bv) : bv_(bv) {
  size_ = bv->size();

  if (size_ > 0) {
    block_ = bv_->blocks_[0];
  }
}

BaseIterator::~BaseIterator() {
  uint32_t block = index_ / BitVector::Block::kBits;
  OnBlockChange(block, static_cast<uint32_t>(bv_->blocks_.size()) - 1);
}

void BaseIterator::OnBlockChange(uint32_t old_block, uint32_t new_block) {
  // If we touched the current block, flush the block to the bitvector.
  if (is_block_changed_) {
    bv_->blocks_[old_block] = block_;
  }

  if (set_bit_count_diff_ != 0) {
    // If the count of set bits has changed, go through all the counts between
    // the old and new blocks and modify them.
    // We only need to go to new_block and not to the end of the bitvector as
    // the blocks after new_block will either be updated in a future call to
    // OnBlockChange or in the destructor.
    for (uint32_t i = old_block + 1; i <= new_block; ++i) {
      int32_t new_count =
          static_cast<int32_t>(bv_->counts_[i]) + set_bit_count_diff_;
      PERFETTO_DCHECK(new_count >= 0);

      bv_->counts_[i] = static_cast<uint32_t>(new_count);
    }
  }

  // Reset the changed flag and cache the new block.
  is_block_changed_ = false;
  block_ = bv_->blocks_[new_block];
}

AllBitsIterator::AllBitsIterator(const BitVector* bv)
    : BaseIterator(const_cast<BitVector*>(bv)) {}

SetBitsIterator::SetBitsIterator(const BitVector* bv)
    : BaseIterator(const_cast<BitVector*>(bv)) {
  set_bit_count_ = bv->GetNumBitsSet();

  if (set_bit_count_ > 0) {
    ReadSetBitBatch(0, 0);
  }
}

void SetBitsIterator::ReadSetBitBatch(uint32_t start_idx,
                                      uint32_t set_bit_idx) {
  PERFETTO_DCHECK(set_bit_index_ % kBatchSize == 0);

  auto start_block = start_idx / BitVector::Block::kBits;
  uint16_t bit_idx_in_start_block = start_idx % BitVector::Block::kBits;

  // Go through each block in the bitvector to try and find the
  // set bit.
  uint32_t set_bit_to_current_index = set_bit_idx;
  for (uint32_t b = start_block; b < bv().blocks_.size(); ++b) {
    const auto& block = bv().blocks_[b];

    // Compute the count to the end of the block noting that the last block
    // needs to use |set_bit_count_| and not the next count in the vector
    // because that is OOB.
    uint32_t set_bit_to_end_of_block =
        b == bv().counts_.size() - 1 ? set_bit_count_ : bv().counts_[b + 1];

    // Optimization 1: If the count of set bits to the end of the block is the
    // same as the count to the current index, we can just skip the whole block
    // without iterating through the bits inside.
    if (set_bit_to_end_of_block == set_bit_to_current_index)
      continue;

    // The start bit in the starting block is different because we need to
    // iterate from the bit at |start_idx| and not from the start of the block.
    uint16_t start_bit = b == start_block ? bit_idx_in_start_block : 0;
    for (uint16_t i = start_bit; i < BitVector::Block::kBits; ++i) {
      BitVector::BlockOffset bo;
      bo.word_idx = i / BitVector::BitWord::kBits;
      bo.bit_idx = i % BitVector::BitWord::kBits;

      // If the bit is not set, just bail out.
      if (!block.IsSet(bo))
        continue;

      // Update |batch_| with the index of the current bit.
      uint32_t batch_idx = set_bit_to_current_index++ % kBatchSize;
      batch_[batch_idx] = b * BitVector::Block::kBits + i;

      // If we've reached as many indicies as the batch can store, just
      // return.
      if (PERFETTO_UNLIKELY(batch_idx == kBatchSize))
        return;

      // Optimization 2: If the count of set bits to the end of the block is
      // the same as the count to the current index, we can just skip the rest
      // of the block as we are guaranteed there are no more set bits.
      if (set_bit_to_end_of_block == set_bit_to_current_index)
        break;
    }
  }

  // We should only get here when we've managed to read all the set bits.
  // End of batch should return from the body of the loop.
  PERFETTO_DCHECK(set_bit_to_current_index == set_bit_count_);
}

}  // namespace internal
}  // namespace trace_processor
}  // namespace perfetto
