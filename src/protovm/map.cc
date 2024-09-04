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

Map::Iterator::Iterator() : it_{}, end_{} {}

Map::Iterator::Iterator(std::map<uint64_t, Node*>::iterator begin,
                        std::map<uint64_t, Node*>::iterator end)
    : it_{begin}, end_{end} {}

Map::Iterator& Map::Iterator::operator++() {
  // Make sure that this works even if current node has been changed or
  // destroyed
  ++it_;
  return *this;
}

Node& Map::Iterator::operator*() const {
  return *it_->second;
}

Map::Iterator::operator bool() const {
  return it_ != end_;
}

void Map::Insert(Node* node) {
  auto* map_node = node->Get<Node::MapNode>();
  assert(map_node);
  auto [it, inserted] = map_.insert({map_node->key, node});
  if (inserted) {
    return;
  }
  // TODO: Node::Destroy(it->second);
  it->second = node;
}

Node* Map::Find(uint64_t key) {
  if (auto it = map_.find(key); it != map_.cend()) {
    return it->second;
  }
  return nullptr;
}

Node* Map::FindLastLowerOrEqual(uint64_t key) {
  auto it = map_.lower_bound(key);

  if (it == map_.cend() || it->first > key) {
    if (it != map_.cbegin()) {
      --it;
      return it->second;
    }
    return nullptr;
  }

  return it->second;
}

void Map::ForEach(const std::function<void(Node*)>& callback) {
  for (auto& [key, value] : map_) {
    callback(value);
  }
}

Map::Iterator Map::Iterate() {
  return Iterator{map_.begin(), map_.end()};
}

size_t Map::Size() const {
  return map_.size();
}

}  // namespace protovm
}  // namespace perfetto
