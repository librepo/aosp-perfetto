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

#include "src/trace_processor/containers/bit_vector_iterators.h"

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
  if (size_ > 0) {
    uint32_t block_idx = index_ / BitVector::Block::kBits;
    uint32_t last_block_idx = static_cast<uint32_t>(bv_->blocks_.size()) - 1;

    // If |index_| == |size_| and the last index was on a block boundary, we
    // can end up one block past the end of the bitvector. Take the
    // min of the block index and the last block
    OnBlockChange(std::min(block_idx, last_block_idx), last_block_idx);
  }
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
  // Ensure that we can never end up in the state where we can't make any
  // progress because the number of bits in a block is greater than our
  // batch size. If the bits were all one in a block, we would always return
  // out of ReadSetBitBatch without doing anything.
  static_assert(BitVector::Block::kBits <= kBatchSize,
                "SetBitIterator batch size too small");

  set_bit_count_ = bv->GetNumBitsSet();

  if (set_bit_count_ > 0) {
    // Read a batch of set bit indices starting at block 0.
    batch_count_ = ReadSetBitBatch(0);

    // Fast forward the iterator to the first index in the freshly read
    // batch of set bots.
    SetIndex(batch_[0]);
  }
}

uint32_t SetBitsIterator::ReadSetBitBatch(uint32_t block_start) {
  const auto& counts = bv().counts_;
  const auto& blocks = bv().blocks_;

  // The precondition for this function is that the previous batch of
  // set bits ended at the start of this block. Verify this is the case.
  PERFETTO_DCHECK(set_bit_index_ == counts[block_start]);

  uint32_t batch_count = 0;
  for (uint32_t i = block_start; i < blocks.size(); ++i) {
    // Find out how many bits are set in this block.
    uint32_t end_count =
        i == blocks.size() - 1 ? set_bit_count_ : counts[i + 1];
    uint32_t count_in_block = end_count - counts[i];

    // If no bits are set, we can just skip the entire block.
    if (count_in_block == 0)
      continue;

    // If there's no space in in the batch for the number of set bits
    // in this block, we have to just skip this block.
    if (batch_count + count_in_block > kBatchSize)
      break;

    // The code below may write one more than |batch_count| because we want to
    // be branch free and not have to check the whether we've hit the
    // count_in_block set bits.
    static_assert(kBatchSize < std::tuple_size<decltype(batch_)>::value,
                  "Need to have extra byte for branch free code");

    // To make the code branch free, we constantly write the current index in
    // the bitvector into the batch vector. However, we only increment the index
    // when the bit is set.
    //
    // In other words, this means we keep overwriting the same index over and
    // over again for every 0 bit and only move to the next index when we see
    // a 1 bit.
    uint32_t bv_index = i * BitVector::Block::kBits;
    blocks[i].IterateAllBits([&batch_count, &bv_index, this](bool is_set) {
      batch_[batch_count] = bv_index++;
      batch_count += is_set;
    });
  }

  // The static assert in the constructor ensures that we always have the
  // ability to write one block to the batch (even if every bit is set).
  // However, the batch size should not be more than the size of the array.
  PERFETTO_DCHECK(batch_count != 0);
  PERFETTO_DCHECK(batch_count <= kBatchSize);
  return batch_count;
}

}  // namespace internal
}  // namespace trace_processor
}  // namespace perfetto
