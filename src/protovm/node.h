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

#ifndef SRC_PROTOVM_NODE_H_
#define SRC_PROTOVM_NODE_H_

#include <variant>

#include "perfetto/protozero/field.h"
#include "perfetto/protozero/proto_decoder.h"

#include "perfetto/protozero/proto_utils.h"
#include "src/protovm/allocator.h"
#include "src/protovm/map.h"
#include "src/protovm/status.h"

namespace perfetto {
namespace protovm {

// TODO: add diagram with example of node hierarchy
struct Node {
  struct Bytes {
    static std::tuple<Bytes, Status> From(Allocator<Node>& allocator,
                                          protozero::ConstBytes data) {
      if (data.size == 0) {
        return {Bytes{nullptr, 0}, Status::kOk};
      }

      auto* copy = allocator.AllocateBytes(data.size);
      if (!copy) {
        return {Bytes{}, Status::kAbort};
      }
      memcpy(copy, data.data, data.size);
      Bytes bytes{copy, data.size};
      return {bytes, Status::kOk};
    }

    void* data;
    size_t size;
  };

  struct Empty {};

  struct MapNode {
    uint64_t key;
    Node* value;  // TODO: rename to value_node (?)
  };

  struct MappedRepeatedField {
    Map key_to_node;
  };

  struct IndexedRepeatedField {
    Map index_to_node;
  };

  struct Message {
    Map field_id_to_node;
  };

  // TODO: support fixed32 and fixed64 as well
  struct VarInt {
    uint64_t value;
  };

  template <class T>
  T* Get() {
    if (!std::holds_alternative<T>(value)) {
      return nullptr;
    }
    return &std::get<T>(value);
  }

  const char* GetTypeName() {
    return std::visit(
        [](auto&& value) {
          using T = std::decay_t<decltype(value)>;
          if constexpr (std::is_same_v<T, Node::Bytes>) {
            return "Bytes";
          } else if constexpr (std::is_same_v<T, Node::Empty>) {
            return "Empty";
          } else if constexpr (std::is_same_v<T, Node::IndexedRepeatedField>) {
            return "IndexedRepeatedField";
          } else if constexpr (std::is_same_v<T, Node::MapNode>) {
            return "MapNode";
          } else if constexpr (std::is_same_v<T, Node::MappedRepeatedField>) {
            return "MappedRepeatedField";
          } else if constexpr (std::is_same_v<T, Node::Message>) {
            return "Message";
          } else if constexpr (std::is_same_v<T, Node::VarInt>) {
            return "VarInt";
          } else {
            static_assert(false, "Not all node types are handled");
          }
        },
        value);
  }

  static Node* ShallowClone(Allocator<Node>& allocator, const Node& node) {
    auto* clone = allocator.AllocateNode();
    if (!clone) {
      return nullptr;
    }
    new (clone) Node{node};
    return static_cast<Node*>(clone);
  }

  template <class T, class... Args>
  static Node* Create(Allocator<Node>& allocator, Args&&... args) {
    auto* p = allocator.AllocateNode();
    if (!p) {
      return nullptr;
    }
    new (p) Node{T{std::forward<Args>(args)...}};
    return static_cast<Node*>(p);
  }

  static void Delete(Node* node, Allocator<Node>& allocator) {
    DeleteReferencedNodes(node, allocator);
    node->~Node();
    allocator.DeallocateNode(node);
  }

  static void DeleteReferencedNodes(Node* node, Allocator<Node>& allocator) {
    if (auto* message = node->Get<Node::Message>()) {
      for (auto it = message->field_id_to_node.Iterate(); it; ++it) {
        Delete(&(*it), allocator);
      }
    } else if (auto* indexed_fields = node->Get<Node::IndexedRepeatedField>()) {
      for (auto it = indexed_fields->index_to_node.Iterate(); it; ++it) {
        Delete(&(*it), allocator);
      }
    } else if (auto* mapped_fields = node->Get<Node::MappedRepeatedField>()) {
      for (auto it = mapped_fields->key_to_node.Iterate(); it; ++it) {
        Delete(&(*it), allocator);
      }
    } else if (auto* map_node = node->Get<Node::MapNode>()) {
      Delete(map_node->value, allocator);
    } else if (auto* bytes = node->Get<Node::Bytes>()) {
      allocator.DeallocateBytes(bytes->data, bytes->size);
    }
  }

  std::variant<Bytes,
               Empty,
               IndexedRepeatedField,
               MapNode,
               MappedRepeatedField,
               Message,
               VarInt>
      value;
};

// TODO: optimize size (?) we can reduce Node's size by a factor 2
//  - std::variant alone has 8B overhead and could replace with old-school
//  union + 1B tag
//  - Node* pointers consume 8B and could replaced with array indices (at most
//  4B)
static_assert(sizeof(Node) == 32, "Let's keep Node's size in check");

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_NODE_H_
