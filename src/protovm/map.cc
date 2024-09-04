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

#include "src/protovm/map.h"

#include "src/protovm/node.h"

namespace perfetto {
namespace protovm {

Map::Iterator::Iterator() : map_{nullptr}, it_{} {}

Map::Iterator::Iterator(Map* map, std::map<uint64_t, Node*>::iterator it)
    : map_{map}, it_{it} {}

Map::Iterator& Map::Iterator::operator++() {
  // Make sure that this works even if current node has been changed or
  // destroyed
  ++it_;
  return *this;
}

Map::Iterator::operator bool() const {
  return map_ && it_ != map_->map_.end();
}

Map& Map::Iterator::GetMap() {
  return *map_;
}

Node& Map::Iterator::GetMapNode() {
  return *it_->second;
}

Node& Map::Iterator::GetValueNode() {
  return *GetMapNode().Get<Node::MapNode>()->value;
}

Map::Iterator Map::Insert(Node& node) {
  auto* map_node = node.Get<Node::MapNode>();
  assert(map_node);
  assert(map_.find(map_node->key) == map_.end());
  auto [it, inserted] = map_.insert({map_node->key, &node});
  return Iterator{this, it};
}

void Map::Remove(Node& node) {
  auto* map_node = node.Get<Node::MapNode>();
  assert(map_node);
  map_.erase(map_node->key);
}

Map::Iterator Map::Find(uint64_t key) {
  if (auto it = map_.find(key); it != map_.cend()) {
    return Iterator{this, it};
  }
  return Iterator{this, map_.end()};
}

Map::Iterator Map::FindLastLowerOrEqual(uint64_t key) {
  auto it = map_.lower_bound(key);

  if (it == map_.cend() || it->first > key) {
    if (it != map_.cbegin()) {
      --it;
      return Iterator{this, it};
    }
    return Iterator{this, map_.end()};
  }

  return Iterator{this, it};
}

Map::Iterator Map::Iterate() {
  return Iterator{this, map_.begin()};
}

size_t Map::Size() const {
  return map_.size();
}

}  // namespace protovm
}  // namespace perfetto
