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

#include "src/protovm/node.h"
#include "src/protovm/tree.h"

#include "src/protovm/intrusive_map.h"

namespace perfetto {
namespace protovm {

RB_PROTOTYPE(RbTree, IntrusiveMapNode, rb_entry, RbTreeCompare)
RB_GENERATE(RbTree, IntrusiveMapNode, rb_entry, IntrusiveMapNode::RbCompare)

// Helper function to recover the outer Node* that is holding a given
// IntrusiveMapNode*.
inline Node& GetOuterNode(IntrusiveMapNode& map_node) {
  // TODO(primiano): wdyt about his? Extremely ugly but works and the compiler
  // optimizes it out. Alas this can't be constexpr because it involves
  // reinterpret_cast.
  const Node tmp{IntrusiveMapNode{0, nullptr}};
  const auto* tmp_map_node = std::get_if<IntrusiveMapNode>(&tmp.value);
  const auto kNodeToInstrusiveMapNodeOffset =
      reinterpret_cast<const char*>(tmp_map_node) -
      reinterpret_cast<const char*>(&tmp);

  auto* node = reinterpret_cast<char*>(&map_node);
  node -= kNodeToInstrusiveMapNodeOffset;
  return *reinterpret_cast<Node*>(node);
}

IntrusiveMap::Iterator::Iterator() : map_{nullptr}, curr_{nullptr} {}

IntrusiveMap::Iterator::Iterator(IntrusiveMap& map, IntrusiveMapNode* node)
    : map_{&map}, curr_{node} {}

IntrusiveMap::Iterator& IntrusiveMap::Iterator::operator++() {
  if (curr_) {
    curr_ = RB_NEXT(RbTree, &head_, curr_);
  }
  return *this;
}

IntrusiveMap::Iterator::operator bool() const {
  return curr_ != nullptr;
}

IntrusiveMap& IntrusiveMap::Iterator::GetMap() {
  return *map_;
}

Node& IntrusiveMap::Iterator::GetMapNode() {
  return GetOuterNode(*curr_);
}

Node& IntrusiveMap::Iterator::GetValueNode() {
  return *curr_->value;
}

IntrusiveMap::IntrusiveMap() : size_{0} {
  head_ = RB_INITIALIZER();
}

IntrusiveMap::Iterator IntrusiveMap::Insert(Node& node) {
  auto* prev = RB_INSERT(RbTree, &head_, node.GetIf<IntrusiveMapNode>());
  assert(!prev);  // RwProto is not supposed to insert the same key twice
  (void)prev;
  ++size_;
  return Iterator{*this, node.GetIf<IntrusiveMapNode>()};
}

void IntrusiveMap::Remove(Node& node) {
  RB_REMOVE(RbTree, &head_, node.GetIf<IntrusiveMapNode>());
  --size_;
}

// Remove a node and return an iterator pointing to the next node. Same semantic
// as std::map::erase().
IntrusiveMap::Iterator IntrusiveMap::Remove(Iterator it) {
  auto* next =
      RB_NEXT(RbTree, &head_, it.GetMapNode().GetIf<IntrusiveMapNode>());
  RB_REMOVE(RbTree, &head_, it.GetMapNode().GetIf<IntrusiveMapNode>());
  --size_;
  return Iterator{*this, next};
}

IntrusiveMap::Iterator IntrusiveMap::Find(uint64_t key) {
  IntrusiveMapNode target{key, nullptr};
  auto* map_node = RB_FIND(RbTree, &head_, &target);
  if (!map_node) {
    return Iterator{};
  }
  return Iterator{*this, map_node};
}

IntrusiveMap::Iterator IntrusiveMap::FindLastLowerOrEqual(uint64_t key) {
  IntrusiveMapNode target{key, nullptr};
  auto* greater_or_equal = RB_NFIND(RbTree, &head_, &target);
  if (!greater_or_equal) {
    auto* max = RB_MAX(RbTree, &head_);
    return Iterator{*this, max};
  }

  if (greater_or_equal->key == key) {
    return Iterator{*this, greater_or_equal};
  }

  auto* lower = RB_PREV(RbTree, &head_, greater_or_equal);

  return Iterator{*this, lower};
}

IntrusiveMap::Iterator IntrusiveMap::Iterate() {
  auto* begin = RB_MIN(RbTree, &head_);
  return Iterator{*this, begin};
}

size_t IntrusiveMap::Size() const {
  return size_;
}

}  // namespace protovm
}  // namespace perfetto
