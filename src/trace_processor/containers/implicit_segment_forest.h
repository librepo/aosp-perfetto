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

#ifndef SRC_TRACE_PROCESSOR_CONTAINERS_IMPLICIT_SEGMENT_FOREST_H_
#define SRC_TRACE_PROCESSOR_CONTAINERS_IMPLICIT_SEGMENT_FOREST_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace perfetto::trace_processor {

// An implementation of a segment tree data structure [1] with parent-child
// relationships being implicit. Furthermore, the requirement for the number of
// values being a power of two, turning the tree into a forest.
//
// Segment trees are a very powerful data structure allowing O(log(n)) aggregate
// queries to be performed on an arbitrary range of elements in an array.
// Specifically, for `T x[n]`, and an associative and commutative operation
// AggOp, segment trees can compute
// ```
//   T y = AggOp()(x[i], x[i + 1], x[i + 2], ..., x[j])
// ```
// in O(log(n)) time.
//
// Practically, in trace processor, this is useful for computing aggregations
// over events in a trace. For example:
// ```
// struct Slice { int64_t ts; int64_t dur; };
// struct MaxDurSlice {
//   Slice operator()(const Slice& a, const Slice& b) {
//     return a.dur < b.dur ? b : a;
//   }
// }
// using HeatMap = ImplicitSegmentForest<Slice, MaxDurSlice>;
// ```
// allows building a "heatmap" of a track in a trace in a UI. This allows
// showing users a visualization of the items in the track when very zoomed out
// allowing skipping rendering slices which are smaller than one pixel.
//
// This implementation takes heavy inspiration from Tristan Hume's
// "IForestIndex" data structure [2] as described in his blog post [3].
//
// [1] https://en.algorithmica.org/hpc/data-structures/segment-trees/
// [2]
// https://github.com/trishume/gigatrace/blob/dfde0d7244f356bdc9aeefb387d904dd8b09d94a/src/iforest.rs
// [3] https://thume.ca/2021/03/14/iforests/
template <typename T, typename AggOp>
class ImplicitSegmentForest {
 public:
  // Iterator over the leaf nodes of the segment tree.
  //
  // Note: the iterator does *not* return internal (non-leaf) nodes.
  class Iterator {
   public:
    explicit Iterator(const T* _value) : value_(_value) {}

    Iterator& operator++() {
      value_ += 2;
      return *this;
    }
    Iterator operator+(uint32_t i) { return Iterator(value_ + i * 2); }
    const T& operator*() const { return *value_; }
    explicit operator bool() const { return value_; }

    bool operator==(const Iterator& it) const { return value_ == it.value_; }
    bool operator!=(const Iterator& it) const { return !(*this == it); }

   private:
    const T* value_;
  };

  // Computes the aggregation (as specified by operator() in AggOp) over all
  // elements in the tree between the indices [start, end).
  //
  // Complexity:
  // This function performs O(log(n)) operations (n = end - start).
  //
  // Returns:
  //  1) std::nullopt:  if start == end
  //  2) values[start]: if start + 1 == end
  //  3) AggOp()(values[start], ..., values[end - 1]) otherwise
  std::optional<T> Query(uint32_t start, uint32_t end) const {
    if (start == end) {
      return std::nullopt;
    }
    const uint32_t in_start = start * 2;
    const uint32_t in_end = end * 2;

    uint32_t first_skip = LargestPrefixInsideSkip(in_start, in_end);
    T aggregated = values_[AggNode(in_start, first_skip)];
    for (uint32_t i = in_start + first_skip; i < in_end;) {
      uint64_t skip = LargestPrefixInsideSkip(i, in_end);
      aggregated = AggOp()(aggregated, values_[AggNode(i, skip)]);
      i += skip;
    }
    return aggregated;
  }

  // Pushes a new element to right-most part of the tree. This index of this
  // element can be used in future calls to |Query|.
  void Push(T v) {
    values_.emplace_back(std::move(v));

    size_t len = values_.size();
    auto levels_to_index = static_cast<uint32_t>(__builtin_ctzl(~len)) - 1;

    size_t cur = len - 1;
    for (uint32_t level = 0; level < levels_to_index; ++level) {
      size_t prev_higher_level = cur - (1 << level);
      values_[prev_higher_level] =
          AggOp()(values_[prev_higher_level], values_[cur]);
      cur = prev_higher_level;
    }
    values_.emplace_back(values_[len - (1 << levels_to_index)]);
  }

  // Iterator to the leaf nodes of the tree (i.e. the nodes pushed directly
  // by the caller into the tree).
  Iterator begin() const { return Iterator(values_.data()); }
  Iterator end() const { return Iterator(values_.data() + values_.size()); }

 private:
  static uint32_t Lsp(uint32_t x) { return x & -x; }
  static uint32_t Msp(uint32_t x) {
    return (1ull << 63) >> (__builtin_clzl(x));
  }
  static uint32_t LargestPrefixInsideSkip(uint32_t min, uint32_t max) {
    return Lsp(min | Msp(max - min));
  }
  static uint32_t AggNode(uint32_t i, uint32_t offset) {
    return i + (offset >> 1) - 1;
  }

  std::vector<T> values_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_IMPLICIT_SEGMENT_FOREST_H_
