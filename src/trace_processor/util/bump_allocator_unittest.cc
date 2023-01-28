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

#include <limits>
#include <random>
#include <vector>

#include "perfetto/ext/base/utils.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {

class BumpAllocatorUnittest : public ::testing::Test {
 public:
  // Allocates |size| bytes of memory with aligned to |align|, writes |size|
  // bytes in the region, reads |size| bytes and then frees the memory.
  //
  // Very useful to check that none of the internal DCHECKs of the allocator
  // fire.
  void AllocateWriteReadAndFree(uint32_t align, uint32_t size) {
    BumpAllocator::AllocId id = allocator_.Alloc(align, size);
    uint8_t* ptr = static_cast<uint8_t*>(allocator_.GetPointer(id));

    std::vector<uint8_t> data(size);
    for (uint32_t i = 0; i < size; ++i) {
      data[i] = static_cast<uint8_t>(rnd_engine_() &
                                     std::numeric_limits<uint8_t>::max());
    }
    memcpy(ptr, data.data(), size);
    ASSERT_EQ(memcmp(ptr, data.data(), size), 0);
    allocator_.Free(id);
  }

 protected:
  std::minstd_rand0 rnd_engine_{0};
  BumpAllocator allocator_;
};

TEST_F(BumpAllocatorUnittest, SmallAllocationSmoke) {
  AllocateWriteReadAndFree(1, 1);
  AllocateWriteReadAndFree(2, 1);
  AllocateWriteReadAndFree(4, 1);
  AllocateWriteReadAndFree(8, 1);
  AllocateWriteReadAndFree(2, 2);
  AllocateWriteReadAndFree(4, 2);
  AllocateWriteReadAndFree(8, 2);
  AllocateWriteReadAndFree(4, 4);
  AllocateWriteReadAndFree(8, 4);
  AllocateWriteReadAndFree(8, 8);

  allocator_.ReleaseMemory();
}

TEST_F(BumpAllocatorUnittest, BigAllocationSmoke) {
  AllocateWriteReadAndFree(8, 16);
  AllocateWriteReadAndFree(8, 20);
  AllocateWriteReadAndFree(8, 24);
  AllocateWriteReadAndFree(8, 32);
  AllocateWriteReadAndFree(8, 33);
  AllocateWriteReadAndFree(8, 48);
  AllocateWriteReadAndFree(8, 51);
  AllocateWriteReadAndFree(8, 64);

  allocator_.ReleaseMemory();
}

TEST_F(BumpAllocatorUnittest, ReleaseAtAnyTime) {
  BumpAllocator::AllocId id = allocator_.Alloc(8, 8);
  allocator_.ReleaseMemory();
  allocator_.Free(id);
  allocator_.ReleaseMemory();
}

TEST_F(BumpAllocatorUnittest, AllocPageSizeChunk) {
  uint32_t page_size = base::GetSysPageSize();
  allocator_ = BumpAllocator(page_size * 2);
  AllocateWriteReadAndFree(1, page_size);
  AllocateWriteReadAndFree(page_size, page_size);
}

TEST_F(BumpAllocatorUnittest, TooBigForChunk) {
  uint32_t page_size = base::GetSysPageSize();
  allocator_ = BumpAllocator(page_size * 2);
  AllocateWriteReadAndFree(1, page_size);
  AllocateWriteReadAndFree(1, page_size - 1);
  AllocateWriteReadAndFree(1, 2);
}

TEST_F(BumpAllocatorUnittest, StressTest) {
  uint32_t page_size = base::GetSysPageSize();
  allocator_ = BumpAllocator(page_size * 2);

  std::minstd_rand0 rnd_engine(0);
  for (int i = 0; i < 1000; i++) {
    uint32_t size = static_cast<uint32_t>(rnd_engine() % page_size);
    uint32_t alignment = static_cast<uint32_t>(rnd_engine() % 12);
    AllocateWriteReadAndFree(1 << alignment, size);
  }
}

}  // namespace trace_processor
}  // namespace perfetto
