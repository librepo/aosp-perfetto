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
#include "perfetto/protozero/field.h"

#include "src/protovm/free_list_allocator.h"
#include "src/protovm/node.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

/*
  A centralized allocator to manage all the memory requests from RwProto. It
  enforces a strict upper bound on memory usage, thus allowing for fine-grained
  control of the overall proto VM's memory footprint.
*/
class Allocator {
 public:
  Allocator(size_t memory_limit_bytes)
      : remaining_memory_bytes_{memory_limit_bytes},
        free_list_{remaining_memory_bytes_} {}

  template <class T, class... Args>
  UniquePtr<Node> CreateNode(Args&&... args) {
    auto* p = free_list_.Allocate();
    if (!p) {
      return nullptr;
    }
    new (p) Node{T{std::forward<Args>(args)...}};
    return UniquePtr<Node>(static_cast<Node*>(p));
  }

  std::tuple<Node::Bytes, Status> CreateBytes(protozero::ConstBytes data) {
    if (data.size == 0) {
      return {Node::Bytes{nullptr, 0}, Status::kOk};
    }

    auto copy = AllocateBytes(data.size);
    if (!copy) {
      return {Node::Bytes{}, Status::kAbort};
    }
    memcpy(copy.get(), data.data, data.size);
    Node::Bytes bytes{std::move(copy), data.size};
    return {std::move(bytes), Status::kOk};
  }

  void Delete(Node* node) {
    DeleteReferencedData(node);
    node->~Node();
    free_list_.Deallocate(node);
  }

  void DeleteReferencedData(Node* node) {
    if (auto* message = node->GetIf<Node::Message>()) {
      for (auto it = message->field_id_to_node.Iterate(); it; ++it) {
        Delete(&it.GetMapNode());
      }
    } else if (auto* indexed_fields =
                   node->GetIf<Node::IndexedRepeatedField>()) {
      for (auto it = indexed_fields->index_to_node.Iterate(); it; ++it) {
        Delete(&it.GetMapNode());
      }
    } else if (auto* mapped_fields = node->GetIf<Node::MappedRepeatedField>()) {
      for (auto it = mapped_fields->key_to_node.Iterate(); it; ++it) {
        Delete(&it.GetMapNode());
      }
    } else if (auto* map_node = node->GetIf<IntrusiveMapNode>()) {
      Delete(map_node->value.release());
    } else if (auto* bytes = node->GetIf<Node::Bytes>()) {
      DeallocateBytes(std::move(bytes->data), bytes->size);
    }
  }

  UniquePtr<void> AllocateBytes(size_t size) {
    if (size > remaining_memory_bytes_) {
      PERFETTO_ELOG("Reached memory limit");
      return nullptr;
    }
    remaining_memory_bytes_ -= size;
    return UniquePtr<void>{malloc(size)};
  }

  void DeallocateBytes(UniquePtr<void> p, size_t size) {
    remaining_memory_bytes_ += size;
    free(p.release());
  }

 private:
  size_t remaining_memory_bytes_;
  FreeListAllocator<sizeof(Node), alignof(Node)> free_list_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_ALLOCATOR_H_
