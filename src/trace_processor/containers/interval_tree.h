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

#ifndef SRC_TRACE_PROCESSOR_CONTAINERS_CENTERED_INTERVAL_TREE_H_
#define SRC_TRACE_PROCESSOR_CONTAINERS_CENTERED_INTERVAL_TREE_H_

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

namespace {
// uint64_t GetMedian(const std::set<uint64_t>& sorted_set) {
//     uint32_t i = 0;
//     uint32_t middle = static_cast<uint32_t>(sorted_set.size()) / 2;
//     for (const auto& point : sorted_set) {
//       if (i == middle) {
//         return point;
//       }
//       i++;
//     }
//     PERFETTO_FATAL("Should not be reached");
// }

}  // namespace

class IntervalTree {
 public:
  struct Interval {
    uint64_t start;
    uint64_t end;
    uint32_t id;

    bool intersects(uint64_t s, uint64_t e) const {
      return e > start && s < end;
    }
  };

  // Takes vector of sorted intervals.
  explicit IntervalTree(std::vector<Interval>& sorted_intervals) {
    root_.reset(new Node(sorted_intervals));
  }

  void FindOverlaps(uint64_t s, uint64_t e, std::vector<uint32_t>& res) const {
    std::vector<Node*> cur{root_.get()};
    while (!cur.empty()) {
      Node* n = cur.back();
      cur.pop_back();

      for (const Interval& i : n->intervals_) {
        if (i.intersects(s, e)) {
          res.push_back(i.id);

          // As we know that each interval overlaps the center, if the interval
          // starts after the |end| we know [start,end] can't intersect the
          // center.
        } else if (i.start > e) {
          break;
        }
      }

      if (e > n->center_ && n->right_node_) {
        cur.push_back(n->right_node_.get());
      }
      if (s < n->center_ && n->left_node_) {
        cur.push_back(n->left_node_.get());
      }
    }
  }

 private:
  struct Node {
    std::vector<Interval> intervals_;
    uint64_t center_ = 0;
    std::unique_ptr<Node> left_node_;
    std::unique_ptr<Node> right_node_;

    explicit Node(std::vector<Interval> new_intervals) {
      uint64_t min = std::numeric_limits<uint64_t>::max();
      uint64_t max = std::numeric_limits<uint64_t>::min();

      for (const auto i : new_intervals) {
        min = std::min(min, i.start);
        max = std::max(max, i.end);
      }

      center_ = (min + max) / 2;

      std::vector<Interval> left;

      uint32_t i = 0;
      for (auto& interval : new_intervals) {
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
      if (i != new_intervals.size()) {
        right_node_.reset(
            new Node({new_intervals.begin() + i, new_intervals.end()}));
      }
    }
  };

  std::unique_ptr<Node> root_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_CENTERED_INTERVAL_TREE_H_
