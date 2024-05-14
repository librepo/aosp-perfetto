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
#include <memory>
#include <vector>

namespace perfetto::trace_processor {

// An implementation of an interval tree data structure, designed to efficiently
// perform overlap queries on a set of intervals. Used by `interval_intersect`,
// where one set of intervals (generally the bigger one) has interval tree
// created based on it, as another queries `FindOverlaps` function for each
// interval.
// As interval tree is build on sorted (by `start`) set of N intervals, the
// complexity of creating a tree goes down from O(N*logN) to O(N) and the
// created tree is optimally balanced. Each call to `FindOverlaps` is O(logN).
class IntervalTree {
 public:
  struct Interval {
    uint32_t start;
    uint32_t end;
    uint32_t id;
  };

  explicit IntervalTree(std::vector<Interval>& intervals) {
    tree_root_ = BuildFromSortedIntervals(
        intervals, 0, static_cast<uint32_t>(intervals.size() - 1));
  }

  // Modifies |overlaps| to contain ids of all intervals in the interval tree
  // that overlap with |interval|.
  void FindOverlaps(Interval interval, std::vector<uint32_t>& overlaps) const {
    FindOverlaps(tree_root_.get(), interval, overlaps);
  }

 private:
  struct Node {
    Interval interval;
    uint32_t max;
    std::unique_ptr<Node> left = nullptr;
    std::unique_ptr<Node> right = nullptr;

    explicit Node(Interval i) : interval(i), max(i.end) {}
  };

  static std::unique_ptr<Node> Insert(std::unique_ptr<Node> root, Interval i) {
    if (root == nullptr) {
      return std::unique_ptr<Node>(new Node(i));
    }

    if (i.start < root->interval.start) {
      root->left = Insert(std::move(root->left), i);
    } else {
      root->right = Insert(std::move(root->right), i);
    }

    if (root->max < i.end) {
      root->max = i.end;
    }

    return root;
  }

  static std::unique_ptr<Node> BuildFromSortedIntervals(
      const std::vector<Interval>& is,
      uint32_t start,
      uint32_t end) {
    if (start > end) {
      return nullptr;
    }

    uint32_t mid = start + (end - start) / 2;
    std::unique_ptr<Node> node(new Node{is[mid]});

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
                           std::vector<uint32_t>& overlaps) {
    if (node == nullptr) {
      return;
    }

    // Found overlap.
    if (node->interval.start < i.end && node->interval.end > i.start) {
      overlaps.push_back(node->interval.id);
    }

    // Try to find overlaps with left.
    if (i.start <= node->interval.start) {
      FindOverlaps(node->left.get(), i, overlaps);
    }

    // Try to find overlaps with right.
    if (i.start < node->max) {
      FindOverlaps(node->right.get(), i, overlaps);
    }
  }

  std::unique_ptr<Node> tree_root_ = nullptr;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_INTERVAL_TREE_H_
