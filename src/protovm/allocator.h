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

#ifndef SRC_PROTOVM_ALLOCATOR_H_
#define SRC_PROTOVM_ALLOCATOR_H_

#include <cstdlib>

#include "perfetto/base/logging.h"

#include "src/protovm/free_list_allocator.h"

namespace perfetto {
namespace protovm {

template <class NodeType>
class Allocator {
 public:
  // TODO:
  // - Have a unique "memory_limit_bytes" parameter here.
  // - Change FreeList to gradually allocate slabs
  //   (pools of nodes) to avoid having a hard limit of nodes.
  // - (maybe?) return NodePtr/NodeId (uint32_t) instead of Node*.
  //   Thus sizeof(Node) will reduce and mapping NodePtr/NodeId
  //   to the corresponding slab becomes easier.
  Allocator(size_t nodes_count, size_t blobs_memory_limit_bytes)
      : blobs_memory_limit_bytes_{blobs_memory_limit_bytes},
        blobs_memory_used_bytes_{0},
        free_list_{nodes_count} {}

  void* AllocateNode() { return free_list_.Allocate(); }

  void DeallocateNode(void* p) { free_list_.Deallocate(p); }

  void* AllocateBytes(size_t size) {
    if (blobs_memory_used_bytes_ + size > blobs_memory_limit_bytes_) {
      PERFETTO_ELOG(
          "Reached blobs memory limit. Currently used: %zu. Latest request: "
          "%zu",
          blobs_memory_used_bytes_, size);
      return nullptr;
    }

    blobs_memory_used_bytes_ += size;
    return malloc(size);
  }

  void DeallocateBytes(void* p, size_t size) {
    blobs_memory_used_bytes_ -= size;
    free(p);
  }

 private:
  size_t blobs_memory_limit_bytes_;
  size_t blobs_memory_used_bytes_;
  FreeList<NodeType> free_list_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_ALLOCATOR_H_
