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

#include <cstdint>
#include <vector>

namespace perfetto::trace_processor {

class IntervalTree {
 public:
  struct Interval {
    uint32_t start;
    uint32_t end;
    uint32_t id;

    Interval GetOverlap(Interval i) const {
      Interval overlap;
      overlap.id = i.id;
      overlap.start = std::max(i.start, start);
      overlap.end = std::min(i.end, end);
      return overlap;
    }
  };

  explicit IntervalTree(std::vector<Interval>& intervals) {
    tree_root_ = BuildFromSortedIntervals(
        intervals, 0, static_cast<uint32_t>(intervals.size() - 1));
  }

  // Returns all overlaps with |interval| that have non zero duration.
  std::vector<Interval> FindOverlaps(Interval interval) const {
    std::vector<Interval> overlaps;
    FindOverlaps(tree_root_, interval, overlaps);
    return overlaps;
  }

 private:
  struct Node {
    Interval interval;
    uint32_t max;
    Node* left = nullptr;
    Node* right = nullptr;

    explicit Node(Interval i) : interval(i), max(i.end) {}
  };

  static Node* Insert(Node* root, Interval i) {
    if (root == nullptr) {
      return new Node(i);
    }

    if (i.start < root->interval.start) {
      root->left = Insert(root->left, i);
    } else {
      root->right = Insert(root->right, i);
    }

    if (root->max < i.end) {
      root->max = i.end;
    }

    return root;
  }

  static Node* BuildFromSortedIntervals(const std::vector<Interval>& is,
                                        uint32_t start,
                                        uint32_t end) {
    if (start > end) {
      return nullptr;
    }

    uint32_t mid = start + (end - start) / 2;
    Node* node = new Node{is[mid]};

    if (mid == 0) {
      node->left = nullptr;
    } else {
      node->left = BuildFromSortedIntervals(is, start, mid - 1);
    }

    node->right = BuildFromSortedIntervals(is, mid + 1, end);

    node->max =
        std::max(node->interval.end,
                 std::max(node->left ? node->left->max : node->interval.end,
                          node->right ? node->right->max : node->interval.end));

    return node;
  }

  static void FindOverlaps(Node* node,
                           const Interval& i,
                           std::vector<Interval>& overlaps) {
    if (node == nullptr) {
      return;
    }

    // Found overlap.
    if (node->interval.start <= i.end && node->interval.end > i.start) {
      overlaps.push_back(i.GetOverlap(node->interval));
    }

    // Try to find overlaps with left.
    if (i.start <= node->interval.start) {
      FindOverlaps(node->left, i, overlaps);
    }

    // Try to find overlaps with right.
    if (i.start < node->max) {
      FindOverlaps(node->right, i, overlaps);
    }
  }

  Node* tree_root_ = nullptr;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_H_
