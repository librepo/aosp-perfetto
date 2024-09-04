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

#ifndef SRC_PROTOVM_INTRUSIVE_MAP_H_
#define SRC_PROTOVM_INTRUSIVE_MAP_H_

#include <cstddef>
#include <cstdint>

#include "src/protovm/tree.h"

namespace perfetto {
namespace protovm {

struct Node;

struct IntrusiveMapNode {
  IntrusiveMapNode(uint64_t k, Node* v) : key{k}, value{v} {}
  RB_ENTRY(IntrusiveMapNode) rb_entry;
  uint64_t key;
  Node* value;

  static int RbCompare(const struct IntrusiveMapNode* a,
                       const struct IntrusiveMapNode* b) {
    return static_cast<int>(static_cast<int64_t>(a->key) -
                            static_cast<int64_t>(b->key));
  }
};

RB_HEAD(RbTree, IntrusiveMapNode);

// TODO(primiano): I'd say this abstraction is good enough for the protovm, but
// we could improve it making it generic (template) and movig it under src/base.
// Do we want to do it now?
class IntrusiveMap {
 public:
  class Iterator {
   public:
    Iterator();
    explicit Iterator(IntrusiveMap& map, IntrusiveMapNode* node);
    Iterator& operator++();
    explicit operator bool() const;
    IntrusiveMap& GetMap();
    Node& GetMapNode();
    Node& GetValueNode();

   private:
    IntrusiveMap* map_;
    IntrusiveMapNode* curr_;
  };

  IntrusiveMap();
  Iterator Insert(Node&);
  void Remove(Node&);
  Iterator Remove(Iterator it);
  Iterator Find(uint64_t key);
  Iterator FindLastLowerOrEqual(uint64_t key);
  Iterator Iterate();
  size_t Size() const;

 private:
  RbTree head_;
  size_t size_;
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_INTRUSIVE_MAP_H_
