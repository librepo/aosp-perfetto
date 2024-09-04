/*
 * Copyright (C) 2024 The Android Open Source Project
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
#include <memory>

#include "perfetto/base/logging.h"

namespace perfetto {
namespace protovm {

template <class T>
class FreeList {
 public:
  explicit FreeList(size_t capacity)
      : capacity_{capacity}, next_free_slot_{0}, storage_{new Slot[capacity]} {
    InitializeSlots();
  }

  void* Allocate() {
    if (next_free_slot_ == INVALID_INDEX) {
      PERFETTO_ELOG("Reached freelist allocator limit");
      return nullptr;
    }

    void* slot = reinterpret_cast<Slot*>(&storage_[next_free_slot_]);
    next_free_slot_ = *std::launder(reinterpret_cast<size_t*>(slot));
    std::launder(reinterpret_cast<size_t*>(slot))->~size_t();
    return slot;
  }

  void Deallocate(void* p) {
    auto* slot = static_cast<Slot*>(p);
    auto slot_index = static_cast<size_t>(slot - &storage_[0]);
    new (p) size_t(next_free_slot_);
    next_free_slot_ = slot_index;
  }

 private:
  using Slot = std::aligned_storage_t<std::max(sizeof(T), sizeof(size_t)),
                                      std::max(alignof(T), alignof(size_t))>;

  size_t capacity_;
  size_t next_free_slot_;
  std::unique_ptr<Slot[]> storage_;
  static constexpr size_t INVALID_INDEX = std::numeric_limits<size_t>::max();

  void InitializeSlots() {
    for (size_t i = 0; i + 1 < capacity_; ++i) {
      void* slot = &storage_[i];
      new (slot) size_t(i + 1);
    }

    void* last_slot = &storage_[capacity_ - 1];
    new (last_slot) size_t(INVALID_INDEX);
  }
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_FREE_LIST_ALLOCATOR_H_
