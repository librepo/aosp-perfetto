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
#include <functional>
#include <map>

namespace perfetto {
namespace protovm {

struct Node;

class Map {
 public:
  class Iterator {
   public:
    Iterator();
    explicit Iterator(std::map<uint32_t, Node*>::iterator begin,
                      std::map<uint32_t, Node*>::iterator end);
    Iterator& operator++();
    Node& operator*() const;
    explicit operator bool() const;

   private:
    std::map<uint32_t, Node*>::iterator it_;
    std::map<uint32_t, Node*>::iterator end_;
  };

  void Insert(Node*);
  Node* Find(uint32_t key);
  Node* FindLastLowerOrEqual(uint32_t key);
  void ForEach(const std::function<void(Node*)>&
                   callback);  // TODO: replace ForEach with Iterate
  Iterator Iterate();
  size_t Size() const;

 private:
  std::map<uint32_t, Node*>
      map_;  // TODO: replace with intrusive rbtree based on Node
};

}  // namespace protovm
}  // namespace perfetto

#endif  // SRC_PROTOVM_MAP_H_
