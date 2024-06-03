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

#ifndef SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_H_
#define SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_H_

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>
#include "perfetto/base/logging.h"

namespace perfetto::trace_processor {

using Ts = uint64_t;
using Id = uint32_t;

// An implementation of a centered interval tree data structure, designed to
// efficiently find all overlap queries on a set of intervals. Centered interval
// tree has a build complexity of O(N*logN) and a query time of O(logN + k),
// where k is the number of overlaps in the dataset.
class IntervalTree {
 public:
  // Maps to one trace processor slice.
  struct Interval {
    Ts start;
    Ts end;
    Id id;
  };

  // Creates an interval tree from the vector of intervals.
  explicit IntervalTree(std::vector<Interval>& sorted_intervals) {
    root_.reset(new Node(sorted_intervals));
  }

  // Modifies |res| to contain Interval::Id of all intervals that overlap
  // interval (s, e). Has a complexity of O(log(size of tree) + (number of
  // overlaps)).
  void FindOverlaps(uint64_t s, uint64_t e, std::vector<Id>& res) const {
    std::vector<Node*> stack{root_.get()};
    while (!stack.empty()) {
      Node* n = stack.back();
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

      if (e > n->center_ && n->right_node_) {
        stack.push_back(n->right_node_.get());
      }
      if (s < n->center_ && n->left_node_) {
        stack.push_back(n->left_node_.get());
      }
    }
  }

 private:
  struct Node {
    std::vector<Interval> intervals_;
    uint64_t center_ = 0;
    std::unique_ptr<Node> left_node_;
    std::unique_ptr<Node> right_node_;

    explicit Node(std::vector<Interval> intervals) {
      // Calculate the center_ of the node, which is the middle of the time
      // spanned by |intervals|.
      Ts min = std::numeric_limits<uint64_t>::max();
      Ts max = std::numeric_limits<uint64_t>::min();
      for (const auto i : intervals) {
        min = std::min(min, i.start);
        max = std::max(max, i.end);
      }
      center_ = (min + max) / 2;

      // Find intervals that overlap the center_ and intervals that belong to
      // the left node (finish before the center_). If an interval starts after
      // the center break and assign all remining intervals to the right node.
      // We can do this as the provided intervals are in sorted order.
      std::vector<Interval> left;
      uint32_t i = 0;
      for (auto& interval : intervals) {
        // Starts after the center. As intervals are sorted on timestamp we
        // know the rest of intervals will go to the right node.
        if (interval.start > center_) {
          break;
        }
        // Finishes before the center.
        if (interval.end < center_) {
          left.push_back(interval);
        }

        // Overlaps the center.
        else {
          intervals_.push_back(interval);
        }
        i++;
      }

      if (!left.empty()) {
        left_node_.reset(new Node(left));
      }

      // Adds all intervals after |i| to the right node.
      if (i != intervals.size()) {
        right_node_.reset(new Node({intervals.begin() + i, intervals.end()}));
      }
    }
  };

  std::unique_ptr<Node> root_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_H_
