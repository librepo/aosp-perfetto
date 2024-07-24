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

#include "src/trace_processor/containers/interval_tree.h"

#include <limits>
#include <tuple>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/utils.h"

namespace perfetto {
namespace trace_processor {

IntervalHandler::~IntervalHandler() = default;
IntervalTree::~IntervalTree() = default;

void IntervalTree::FindOverlaps(uint64_t s,
                                uint64_t e,
                                std::vector<Id>& res) const {
  std::vector<const Node*> stack{nodes_.data() + root_};
  while (!stack.empty()) {
    const Node* n = stack.back();
    stack.pop_back();

    for (const Interval& i : n->intervals_) {
      // As we know that each interval overlaps the center, if the interval
      // starts after the |end| we know [start,end] can't intersect the
      // center.
      if (i.start > e) {
        break;
      }

      if (e > i.start && s < i.end) {
        res.push_back(i.id);
      }
    }

    if (e > n->center_ &&
        n->right_node_ != std::numeric_limits<size_t>::max()) {
      stack.push_back(&nodes_[n->right_node_]);
    }
    if (s < n->center_ && n->left_node_ != std::numeric_limits<size_t>::max()) {
      stack.push_back(&nodes_[n->left_node_]);
    }
  }
}

// Modifies |res| to contain all overlaps (as Intervals) that overlap interval
// (s, e). Has a complexity of O(log(size of tree) + (number of overlaps)).
void IntervalTree::FindOverlaps(Ts s, Ts e, std::vector<Interval>& res) const {
  std::vector<const Node*> stack{nodes_.data() + root_};
  while (!stack.empty()) {
    const Node* n = stack.back();
    stack.pop_back();

    for (const Interval& i : n->intervals_) {
      // As we know that each interval overlaps the center, if the interval
      // starts after the |end| we know [start,end] can't intersect the
      // center.
      if (i.start > e) {
        break;
      }

      if (e > i.start && s < i.end) {
        Interval new_int;
        new_int.start = std::max(s, i.start);
        new_int.end = std::min(e, i.end);
        new_int.id = i.id;
        res.push_back(new_int);
      }
    }

    if (e > n->center_ &&
        n->right_node_ != std::numeric_limits<size_t>::max()) {
      stack.push_back(&nodes_[n->right_node_]);
    }
    if (s < n->center_ && n->left_node_ != std::numeric_limits<size_t>::max()) {
      stack.push_back(&nodes_[n->left_node_]);
    }
  }
}
}  // namespace trace_processor
}  // namespace perfetto
