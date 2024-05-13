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

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "perfetto/base/logging.h"

namespace perfetto::trace_processor {

class IntervalTree {
 public:
  using Id = uint32_t;

  struct Interval {
    uint32_t start;
    uint32_t end;
    Id id;

    Interval Overlap(Interval i) const {
      Interval overlap;
      overlap.id = i.id;
      overlap.start = std::max(i.start, start);
      overlap.end = std::min(i.end, end);
      return overlap;
    }
  };

  explicit IntervalTree(std::vector<Interval>& is) {
    for (const auto& i : is) {
      Insert(i);
    }
  }

  static IntervalTree CreateFromSorted(const std::vector<Interval>& is) {
    return IntervalTree(
        buildIntervalTree(is, 0, static_cast<uint32_t>(is.size() - 1)));
  }

  std::vector<Interval> Query(Interval i) const {
    std::vector<Interval> overlaps;
    FindOverlaps(tree_root_, i, overlaps);
    return overlaps;
  }

  // Returns the number of elements pushed into the forest.
  uint32_t size() const { PERFETTO_FATAL("Not implemented"); }

 private:
  struct Node {
    Interval interval;
    uint32_t max;
    Node* left = nullptr;
    Node* right = nullptr;

    explicit Node(Interval i) : interval(i), max(i.end) {}
  };

  void Insert(Interval i) { tree_root_ = Insert(tree_root_, i); }

  explicit IntervalTree(Node* tree_root) : tree_root_(tree_root) {}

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

  static Node* buildIntervalTree(const std::vector<Interval>& is,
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
      node->left = buildIntervalTree(is, start, mid - 1);
    }

    node->right = buildIntervalTree(is, mid + 1, end);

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
      overlaps.push_back(i.Overlap(node->interval));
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
