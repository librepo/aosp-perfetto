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

#ifndef SRC_PROTOVM_MAP_H_
#define SRC_PROTOVM_MAP_H_

#include <cstdint>
#include <map>

namespace perfetto {
namespace protovm {

struct Node;

// An intrusive map operating on instances of Node::MapNode
class Map {
 public:
  class Iterator {
   public:
    Iterator();
    explicit Iterator(Map* map, std::map<uint64_t, Node*>::iterator it);
    Iterator& operator++();
    explicit operator bool() const;
    Map& GetMap();
    Node& GetMapNode();
    Node& GetValueNode();

   private:
    Map* map_;
    std::map<uint64_t, Node*>::iterator it_;
  };

  Iterator Insert(Node&);
  void Remove(Node&);
  Iterator Find(uint64_t key);
  Iterator FindLastLowerOrEqual(uint64_t key);
  Iterator Iterate();
  size_t Size() const;

 private:
  std::map<uint64_t, Node*>
      map_;  // TODO: replace with intrusive rbtree based on Node::MapNode
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_MAP_H_
