/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/util/bump_allocator.h"

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {
namespace trace_processor {
namespace {

// TODO(266983484): consider using base::PagedMemory unless a) we are on a
// platform where that doesn't make sense (WASM) b) we are trying to do heap
// profiling.
base::AlignedUniquePtr<uint8_t[]> Allocate(uint32_t alignment, uint32_t size) {
  uint8_t* ptr = static_cast<uint8_t*>(base::AlignedAlloc(alignment, size));
  // Poison the region to try and catch out of bound accesses.
  PERFETTO_ASAN_POISON(ptr, size);
  return base::AlignedUniquePtr<uint8_t[]>(ptr);
}

}  // namespace

BumpAllocator::BumpAllocator(uint32_t chunk_alloc_size)
    : chunk_alloc_size_(chunk_alloc_size) {
  PERFETTO_CHECK(chunk_alloc_size_ > 0);
  PERFETTO_CHECK(chunk_alloc_size_ % base::GetSysPageSize() == 0);
}

BumpAllocator::~BumpAllocator() {
  for (const auto& chunk : chunks_) {
    PERFETTO_CHECK(chunk.total_allocations == chunk.freed_allocations);
  }
}

BumpAllocator::AllocId BumpAllocator::Alloc(uint32_t alignment, uint32_t size) {
  PERFETTO_DCHECK(base::IsPowerOfTwo(alignment));

  // To allow us to add ASAN guards, we require that allocations are always
  // at least |base::GetSysPageSize()| smaller than |chunk_size_|.
  PERFETTO_CHECK(size <= chunk_alloc_size_ - base::GetSysPageSize());

  // Check if we have space to service this allocation in the current chunk.
  base::Optional<AllocId> alloc_id = AllocInLastChunk(alignment, size);
  if (alloc_id) {
    return *alloc_id;
  }

  // Create the new chunk which matches the alignment of this request.
  Chunk chunk;
  chunk.allocation = Allocate(alignment, chunk_alloc_size_);
  chunk.bump_ptr = chunk.allocation.get();
  chunks_.emplace_back(std::move(chunk));

  // Ensure that the total amount of allocated data, is less the limit. This is
  // required so AllocId can stay within 32-bits.
  uint64_t total_chunk_alloc =
      chunks_.size() * static_cast<uint64_t>(chunk_alloc_size_);
  PERFETTO_CHECK(total_chunk_alloc <= kTotalChunkAllocLimit);

  // This time the allocation should definitely succeed in the last chunk (which
  // we just added).
  alloc_id = AllocInLastChunk(alignment, size);
  PERFETTO_CHECK(alloc_id);
  return *alloc_id;
}

void BumpAllocator::Free(AllocId id) {
  uint32_t chunk_idx = id.packed_chunk_idx_and_offset / chunk_alloc_size_;
  Chunk& chunk = chunks_[chunk_idx];
  chunk.freed_allocations++;
  VerifyChunkInvariants(chunk);
}

void* BumpAllocator::GetPointer(AllocId id) {
  uint32_t chunk_idx = id.packed_chunk_idx_and_offset / chunk_alloc_size_;
  uint32_t offset = id.packed_chunk_idx_and_offset % chunk_alloc_size_;

  PERFETTO_DCHECK(chunk_idx < chunks_.size());
  Chunk& chunk = chunks_[chunk_idx];
  PERFETTO_DCHECK(chunk.freed_allocations < chunk.total_allocations);
  VerifyChunkInvariants(chunk);

  void* res = chunk.allocation.get() + offset;
  PERFETTO_DCHECK(res < chunk.allocation.get() + chunk_alloc_size_);
  return res;
}

void BumpAllocator::ReleaseMemory() {
  if (chunks_.empty()) {
    return;
  }

  // Don't free the last chunk as it should always be available for allocating
  // more data to.
  for (uint32_t i = 0; i < chunks_.size() - 1; ++i) {
    Chunk& chunk = chunks_[i];
    if (chunk.freed_allocations < chunk.total_allocations) {
      continue;
    }
    PERFETTO_DCHECK(chunk.freed_allocations == chunk.total_allocations);
    chunk.allocation.reset();
    chunk.bump_ptr = nullptr;
  }
}

base::Optional<BumpAllocator::AllocId> BumpAllocator::AllocInLastChunk(
    uint32_t alignment,
    uint32_t size) {
  if (chunks_.empty()) {
    return base::nullopt;
  }

  // TODO(266983484): consider switching this to bump downwards instead of
  // upwards for more efficient code generation.
  Chunk& chunk = chunks_.back();
  VerifyChunkInvariants(chunk);

  // Align the pointer to the |alignment| specified.
  static_assert(sizeof(size_t) == sizeof(uint8_t*),
                "size_t does not equal size of pointer");
  uint8_t* alloc_ptr = reinterpret_cast<uint8_t*>(
      base::AlignUp(alignment, reinterpret_cast<size_t>(chunk.bump_ptr)));

  // If ASAN is enabled, reserve 8 bytes for that will stay posioned so that we
  // can detect past-the-end accesses.
  uint32_t asan_keep_poisoned_bytes;
#if PERFETTO_IS_ASAN_ENABLED()
  asan_keep_poisoned_bytes = 8;
#else
  asan_keep_poisoned_bytes = 0;
#endif

  // If the allocation ends up after this chunk, we cannot service it in this
  // chunk.
  uint8_t* alloc_end_ptr = alloc_ptr + size + asan_keep_poisoned_bytes;
  uint8_t* chunk_end_ptr = chunk.allocation.get() + chunk_alloc_size_;
  if (alloc_end_ptr > chunk_end_ptr) {
    return base::nullopt;
  }

  // Set the new pointer equal to the end of this allocation and increment the
  // allocation counter.
  chunk.bump_ptr = alloc_end_ptr;
  chunk.total_allocations++;

  // Unpoison the allocation range to allow access to it on ASAN builds.
  PERFETTO_ASAN_UNPOISON(alloc_ptr, size);

  VerifyChunkInvariants(chunk);

  // Compute the offset of this allocation relative to the start of this chunk.
  uint32_t alloc_offset_mask = chunk_alloc_size_ - 1;
  uint32_t alloc_offset =
      static_cast<uint32_t>(alloc_ptr - chunk.allocation.get());
  PERFETTO_DCHECK((alloc_offset & ~alloc_offset_mask) == 0);

  // Compute the index of the chunk: by multiplying by |chunk_alloc_size_|, we
  // are essentially shifting by log2(|chunk_alloc_size_|): this saves us from
  // actually needing to compute that.
  uint32_t chunk_idx_bits =
      chunk_alloc_size_ * static_cast<uint32_t>(chunks_.size() - 1);
  uint32_t alloc_offset_bits = alloc_offset & alloc_offset_mask;

  // The allocation id is simply the bitwise or of the chunk index bits and the
  // offset bits: they should never have any bits in common.
  PERFETTO_DCHECK((chunk_idx_bits & alloc_offset_bits) == 0);
  return AllocId{chunk_idx_bits | alloc_offset_bits};
}

void BumpAllocator::VerifyChunkInvariants(const Chunk& chunk) {
  // 1) The allocation must exist
  PERFETTO_DCHECK(chunk.allocation);

  // 2) The bump pointer must remain in the bounds of the chunk allocation.
  PERFETTO_DCHECK(chunk.allocation.get() <= chunk.bump_ptr);
  PERFETTO_DCHECK(chunk.bump_ptr <= chunk.allocation.get() + chunk_alloc_size_);

  // 3) There should always be at least as many allocations as allocations which
  // have been freed.
  PERFETTO_DCHECK(chunk.freed_allocations <= chunk.total_allocations);
}

}  // namespace trace_processor
}  // namespace perfetto
