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
uint64_t GetMedian(const std::set<uint64_t> sorted_set) {
  uint32_t i = 0;
  PERFETTO_CHECK(std::is_sorted(sorted_set.begin(), sorted_set.end()));
  uint32_t middle = static_cast<uint32_t>(sorted_set.size()) / 2;
  for (const auto& point : sorted_set) {
    if (i == middle) {
      return point;
    }
    i++;
  }
  PERFETTO_FATAL("Should not be reached");
}

}  // namespace

class IntervalTree {
 public:
  struct Interval {
    uint64_t start;
    uint64_t end;
    uint32_t id;

    bool contains(uint64_t p) const { return p < end && p > start; }
    bool intersects(const Interval& i) const {
      return i.end > start && i.start < end;
    }

    bool operator<(const IntervalTree::Interval& b) const { return id < b.id; }
  };

  // Takes vector of sorted intervals.
  explicit IntervalTree(std::vector<Interval>& sorted_intervals) {
    root_.reset(new Node(sorted_intervals));
  }

  void FindOverlaps(uint64_t s, uint64_t e, std::vector<uint32_t>& res) {
    res = root_->query({s, e, 0});
  }

 private:
  struct Node {
    std::map<Interval, std::vector<Interval>> intervals{};
    uint64_t center = 0;
    std::unique_ptr<Node> left_node;
    std::unique_ptr<Node> right_node;

    explicit Node(std::vector<Interval> new_intervals) {
      std::set<uint64_t> sorted_endpoints;
      for (const auto i : new_intervals) {
        sorted_endpoints.insert(i.start);
        sorted_endpoints.insert(i.end);
      }

      center = GetMedian(sorted_endpoints);

      std::vector<Interval> left;
      std::vector<Interval> right;

      for (auto& i : new_intervals) {
        if (i.end < center) {
          left.push_back(i);
        } else if (i.start > center) {
          right.push_back(i);
        } else {
          auto posting_it = intervals.find(i);
          if (posting_it == intervals.end()) {
            intervals.insert({i, std::vector<Interval>{i}});
          } else {
            posting_it->second.push_back(i);
          }
        }
      }

      if (!left.empty()) {
        left_node.reset(new Node(left));
      }
      if (!right.empty()) {
        right_node.reset(new Node(right));
      }
    }

    std::vector<Interval> stab(uint64_t p) {
      std::vector<Interval> res;
      for (const auto& [i, list] : intervals) {
        if (i.contains(p)) {
          for (const auto& overlap : list) {
            res.push_back(overlap);
          }
        } else if (i.start > p) {
          break;
        }
      }

      if (p < center && left_node) {
        auto x = stab(p);
        res.insert(res.end(), x.begin(), x.end());
      } else if (p > center && right_node) {
        auto x = stab(p);
        res.insert(res.end(), x.begin(), x.end());
      }
      return res;
    }

    std::vector<uint32_t> query(Interval q) {
      std::vector<uint32_t> res;
      for (const auto& [i, list] : intervals) {
        if (i.intersects(q)) {
          for (const auto& overlap : list) {
            res.push_back(overlap.id);
          }
        } else if (i.start > q.end) {
          break;
        }
      }

      if (q.start < center && left_node) {
        auto x = left_node->query(q);
        res.insert(res.end(), x.begin(), x.end());
      } else if (q.end > center && right_node) {
        auto x = right_node->query(q);
        res.insert(res.end(), x.begin(), x.end());
      }

      return res;
    }
  };

  std::unique_ptr<Node> root_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_CENTERED_INTERVAL_TREE_H_
