/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_UTIL_BUMP_ALLOCATOR_H_
#define SRC_TRACE_PROCESSOR_UTIL_BUMP_ALLOCATOR_H_

#include <cstdint>
#include <limits>
#include <memory>
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {
namespace trace_processor {

// A simple memory allocator which "bumps" a pointer to service allocations.
// See [1] for more details for an overview of bump allocators.
//
// This implementation works by obtaining a large chunk of memory from the
// system allocator (i.e. from malloc). Every allocation uses that chunk as long
// as there is free space inside. Once an allocation is requested which does not
// fit in that chunk, a new chunk is requested from the ssytem.
//
// IMPORTANT: allocations within |base::GetSysPageSize()| of |chunk_size| are
// *not* allowed and will cause a CHECK.
//
// IMPORTANT: this allocator can allocate a total of 4GB of memory (2^32). Once
// this is exhausted, any further allocation will cause a CHECK.
//
// IMPORTANT: all allocations *must* be explicitly freed before destroying this
// object. The destructor will CHECK if it detects any allocation which is
// unfreed.
//
// [1] https://rust-hosted-langs.github.io/book/chapter-simple-bump.html
class BumpAllocator {
 public:
  struct AllocId {
    // AllocId are 32-bit. The top (32 - n) bits are the index of the Chunk with
    // the remaining n bits being the offset within the Chunk with
    // n = log2(chunk_size_).
    //
    // For example, if the chunk size is 1MB, n = 20 (since 1MB = 2^20) bits
    // are used for the offset and 32 - 20 = 12 bits are used for the chunk
    // index.
    uint32_t packed_chunk_idx_and_offset;
  };

  static constexpr uint32_t kDefaultChunkAllocSize = 1 * 1024 * 1024;

  // We cannot support than more than 4GB of total allocations as that would
  // cause us to overflow uint32_t when assigning ids.
  static constexpr uint64_t kTotalChunkAllocLimit = 4ull * 1024 * 1024 * 1024;

  // Creates a bump allocator with chunks requested from the system sized to
  // |chunk_size|.
  //
  // |chunk_size| must be a multiple of |base::GetSysPageSize()|.
  explicit BumpAllocator(uint32_t chunk_alloc_size = kDefaultChunkAllocSize);

  // Verifies that all calls to |Alloc| were paired with matching calls to
  // |Free|.
  ~BumpAllocator();

  BumpAllocator(BumpAllocator&&) = default;
  BumpAllocator& operator=(BumpAllocator&&) = default;

  // Allocates |size| bytes aligned to |alignment| bytes. Returns an
  // |AllocId| which can be converted to a pointer using |IdToPointer|.
  //
  // Requirements:
  // * |alignment| must be a power of two
  // * |size| must be at least |base::GetSysPageSize()| less than |chunk_size|
  //   passed to the constructor.
  AllocId Alloc(uint32_t alignment, uint32_t size);

  // Frees an allocation previously allocated by |Alloc|. This function is *not*
  // idempotent.
  //
  // Once this function returns, |id| is no longer valid for any use. Trying
  // to use it further (e.g. to passing to other methods including Free itself)
  // will cause undefined behaviour.
  void Free(AllocId id);

  // Given an AllocationId, returns a pointer which can be read from/written to.
  //
  // The caller is only allowed to access up to |size| bytes, where |size| ==
  // the |size| argument to Alloc.
  void* GetPointer(AllocId);

  // Attempts to release any unused chunks back to the system.
  void ReleaseMemory();

 private:
  struct Chunk {
    // The allocation from the system for this chunk.
    base::AlignedUniquePtr<uint8_t[]> allocation;

    // The bump pointer, which points inside |data|, and is incremented to
    // service |Alloc| requests.
    uint8_t* bump_ptr = nullptr;

    // The total number of allocations in this chunk.
    uint32_t total_allocations = 0;

    // The number of allocations which have been freed in this chunk.
    uint32_t freed_allocations = 0;
  };

  base::Optional<AllocId> AllocInLastChunk(uint32_t alignment, uint32_t size);
  void VerifyChunkInvariants(const Chunk&);

  std::vector<Chunk> chunks_;

  // The size of |data| in each Chunk in |chunks_|.
  uint32_t chunk_alloc_size_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_UTIL_BUMP_ALLOCATOR_H_
