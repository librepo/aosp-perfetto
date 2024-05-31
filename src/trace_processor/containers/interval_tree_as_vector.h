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
    uint32_t tree_size =
        (1 << static_cast<uint32_t>(std::ceil(log2(sorted_intervals.size()))));
    tree_ = std::vector<std::optional<Node>>(tree_size, std::nullopt);
    tree_[0] = buildTree(sorted_intervals, 0,
                         static_cast<int32_t>(sorted_intervals.size()) - 1, 0);
  }

  void FindOverlaps(uint64_t start,
                    uint64_t end,
                    std::vector<uint32_t>& overlaps) const {
    FindOverlaps(0, start, end, overlaps);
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

    uint32_t left_idx = 2 * root + 1;
    uint32_t right_idx = 2 * root + 2;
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
    root_node.max = std::max(std::max(max_left, max_right), root_i.end);

    return root_node;
  }

  // Recursive function to find overlaps (modified to use node indices)
  void FindOverlaps(uint32_t root,
                    uint64_t start,
                    uint64_t end,
                    std::vector<uint32_t>& overlaps) const {
    auto root_node = tree_[root];
    if (!root_node.has_value()) {
      return;
    }

    if (root_node->i.start < end && root_node->i.end > start) {
      overlaps.push_back(root_node->i.id);
    }

    if (start <= root_node->i.start && root_node->has_left) {
      FindOverlaps(2 * root + 1, start, end, overlaps);
    }

    if (start < root_node->max && root_node->has_right) {
      FindOverlaps(2 * root + 2, start, end, overlaps);
    }
  }

  std::vector<std::optional<Node>> tree_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_AS_VECTOR_H_
