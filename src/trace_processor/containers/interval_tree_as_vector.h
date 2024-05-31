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

#ifndef SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_AS_VECTOR_H_
#define SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_AS_VECTOR_H_

#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <vector>
#include "perfetto/base/logging.h"

namespace perfetto::trace_processor {
namespace {
inline uint32_t left(uint32_t cur) {
  return 2 * cur;
}
inline uint32_t right(uint32_t cur) {
  return 2 * cur + 1;
}
}  // namespace

class IntervalTree {
 public:
  struct Interval {
    uint64_t start;
    uint64_t end;
    uint32_t id;
  };
  struct Node {
    Interval i;
    uint64_t max = 0;
    bool has_left = false;
    bool has_right = false;
  };

  // Constructor that builds the tree and stores it in a vector
  explicit IntervalTree(const std::vector<Interval>& sorted_intervals) {
    uint32_t tree_size = 2 * static_cast<uint32_t>(sorted_intervals.size());
    tree_ = std::vector<std::optional<Node>>(tree_size, std::nullopt);
    tree_[1] = buildTree(sorted_intervals, 0,
                         static_cast<int32_t>(sorted_intervals.size()) - 1, 1);
  }

  void FindOverlaps(uint64_t start,
                    uint64_t end,
                    std::vector<uint32_t>& overlaps) const {
    std::vector<uint32_t> cur{1};
    while (!cur.empty()) {
      uint32_t cur_idx = cur.back();
      cur.pop_back();

      auto cur_node = tree_[cur_idx];
      if (!cur_node.has_value()) {
        continue;
      }
      if (cur_node->i.start < end && cur_node->i.end > start) {
        overlaps.push_back(cur_node->i.id);
      }

      if (start <= cur_node->i.start && cur_node->has_left) {
        cur.push_back(left(cur_idx));
      }

      if (start < cur_node->max && cur_node->has_right) {
        cur.push_back(right(cur_idx));
      }
    }
  }

 private:
  std::optional<Node> buildTree(const std::vector<Interval>& intervals,
                                int32_t start,
                                int32_t end,
                                uint32_t root) {
    if (start > end) {
      return std::nullopt;
    }

    int32_t mid = start + (end - start) / 2;
    PERFETTO_DCHECK(mid < static_cast<int32_t>(intervals.size()));
    PERFETTO_DCHECK(root < static_cast<uint32_t>(tree_.size()));
    Interval root_i = intervals[static_cast<uint64_t>(mid)];

    uint32_t left_idx = left(root);
    uint32_t right_idx = right(root);
    // Recursively build left and right subtrees, updating indices accordingly
    auto maybe_left = buildTree(intervals, start, mid - 1, left_idx);
    auto maybe_right = buildTree(intervals, mid + 1, end, right_idx);

    Node root_node;
    root_node.i = root_i;

    uint64_t max_left = std::numeric_limits<uint64_t>::min();
    if (maybe_left.has_value()) {
      max_left = maybe_left->max;
      tree_[left_idx] = maybe_left;
      root_node.has_left = true;
    }

    uint64_t max_right = std::numeric_limits<uint64_t>::min();
    if (maybe_right.has_value()) {
      max_left = maybe_right->max;
      tree_[right_idx] = maybe_right;
      root_node.has_right = true;
    }
    root_node.max = std::max({max_left, max_right, root_i.end});

    return root_node;
  }

  std::vector<std::optional<Node>> tree_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_AS_VECTOR_H_
