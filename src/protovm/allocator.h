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

#ifndef SRC_PROTOVM_ALLOCATOR_H_
#define SRC_PROTOVM_ALLOCATOR_H_

#include <cstdlib>

#include "perfetto/protozero/field.h"

#include "src/protovm/error_handling.h"
#include "src/protovm/free_list_allocator.h"
#include "src/protovm/node.h"

namespace perfetto {
namespace protovm {

// A centralized allocator to manage all the memory requests from RwProto. It
// enforces a strict memory usage limit, thus allowing fine-grained control of
// the overall proto VM's memory footprint.
class Allocator {
 public:
  explicit Allocator(size_t memory_limit_bytes);
  StatusOr<Node::Bytes> CreateBytes(protozero::ConstBytes data);
  void Delete(Node* node);
  void DeleteReferencedData(Node* node);
  UniquePtr<void> AllocateBytes(size_t size);
  void DeallocateBytes(UniquePtr<void> p, size_t size);

  template <class T, class... Args>
  StatusOr<UniquePtr<Node>> CreateNode(Args&&... args) {
    auto* p = free_list_.Allocate();
    if (!p) {
      PERFETTO_ABORT(
          "Failed to allocate node (%zu bytes). Memory limit: %zu [bytes]. "
          "Remaining: %zu "
          "[bytes].)",
          sizeof(Node), memory_limit_bytes_, remaining_memory_bytes_);
    }
    new (p) Node{T{std::forward<Args>(args)...}};
    return UniquePtr<Node>(static_cast<Node*>(p));
  }

 private:
  size_t memory_limit_bytes_;
  size_t remaining_memory_bytes_;
  FreeListAllocator<sizeof(Node), alignof(Node)> free_list_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_ALLOCATOR_H_
