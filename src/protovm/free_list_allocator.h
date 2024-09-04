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

#ifndef SRC_PROTOVM_FREE_LIST_ALLOCATOR_H_
#define SRC_PROTOVM_FREE_LIST_ALLOCATOR_H_

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace protovm {

// An efficient allocator for elements with fixed size and alignment
// requirements.
//
// Key features:
//
// - Slab allocation: instead of requesting memory for each individual element,
//   it allocates large chunks of memory (slabs) upfront, where each slab can
//   hold multiple elements.
//
// - Free list management: a free list keeps track of available elements within
//   the allocated slabs. When a request for allocation comes in, the allocator
//   simply takes an element from the free list. Deallocation returns the
//   element back to the free list.
template <size_t ElementSize, size_t ElementAlign>
class FreeListAllocator {
 public:
  explicit FreeListAllocator(size_t& remaining_memory_bytes)
      : remaining_memory_bytes_{remaining_memory_bytes},
        next_free_slot_{nullptr} {}

  void* Allocate() {
    if (!next_free_slot_) {
      auto slab = CreateSlab();
      if (!slab) {
        return nullptr;
      }
      slabs_.push_back(std::move(slab));
      next_free_slot_ = &slabs_.back()[0];
    }

    auto* slot = next_free_slot_;
    next_free_slot_ = slot->next;
    return &slot->element;
  }

  void Deallocate(void* p) {
    auto* slot = static_cast<Slot*>(p);
    slot->next = next_free_slot_;
    next_free_slot_ = slot;
  }

  static constexpr size_t kSlabCapacity = 64;

 private:
  union Slot {
    Slot* next;
    std::aligned_storage_t<ElementSize, ElementAlign> element;
  };

  std::unique_ptr<Slot[]> CreateSlab() {
    if (sizeof(Slot[kSlabCapacity]) > remaining_memory_bytes_) {
      // TODO: include into stacktrace
      PERFETTO_ELOG("Reached memory limit");
      return nullptr;
    }

    auto slab = std::unique_ptr<Slot[]>(new Slot[kSlabCapacity]);
    remaining_memory_bytes_ -= sizeof(Slot[kSlabCapacity]);

    for (size_t i = 0; i + 1 < kSlabCapacity; ++i) {
      auto& slot = slab[i];
      auto& next_slot = slab[i + 1];
      slot.next = &next_slot;
    }

    auto& last_slot = slab[kSlabCapacity - 1];
    last_slot.next = nullptr;

    return slab;
  }

  size_t& remaining_memory_bytes_;
  Slot* next_free_slot_;
  std::vector<std::unique_ptr<Slot[]>> slabs_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_FREE_LIST_ALLOCATOR_H_
