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

#include "src/protovm/intrusive_map.h"
#include "src/protovm/scalar.h"

namespace perfetto {
namespace protovm {

struct Node {
  struct Bytes {
    void* data;
    size_t size;
  };

  struct Empty {};

  struct MappedRepeatedField {
    IntrusiveMap key_to_node;
  };

  struct IndexedRepeatedField {
    IntrusiveMap index_to_node;
  };

  struct Message {
    IntrusiveMap field_id_to_node;
  };

  template <class T>
  T* GetIf() {
    return std::get_if<T>(&value);
  }

  template <class T>
  const T* GetIf() const {
    return std::get_if<T>(&value);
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
          } else if constexpr (std::is_same_v<T, IntrusiveMapNode>) {
            return "IntrusiveMapNode";
          } else if constexpr (std::is_same_v<T, Node::MappedRepeatedField>) {
            return "MappedRepeatedField";
          } else if constexpr (std::is_same_v<T, Node::Message>) {
            return "Message";
          } else if constexpr (std::is_same_v<T, Scalar>) {
            return "Scalar";
          } else {
            return "<unknown>";
          }
        },
        value);
  }

  std::variant<Bytes,
               Empty,
               IndexedRepeatedField,
               IntrusiveMapNode,
               MappedRepeatedField,
               Message,
               Scalar>
      value;
};

// TODO(primiano): if we really want we can probably optimize this size by a
// factor ~2.
//  - std::variant alone has 8B overhead and could be replaced with an
//  old-school union + 1B tag
//  - Node* pointers consume 8B and could be replaced with freelist IDs/indices
//  (at most 4B). However we should touch the rbtree implementation to deal with
//  IDs instead of pointers.
static_assert(sizeof(Node) <= 56, "Let's keep Node's size in check");

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_NODE_H_
