/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FLAT_SET_H_
#define INCLUDE_PERFETTO_EXT_BASE_FLAT_SET_H_

#include <algorithm>
#include <vector>

// A memory-dense, set::set-like container that stores contents
// in a vector. It performs very well for cases where:
// 1. A high number of dupes is expected (e.g. pid tracking in ftrace).
// 2. The working set is small (hundreds of elements).

// Design:
// It is based on a flat vector of variable size N.
// At any time, the first entries [0, sorted_size_) will be sorted and the
// remaining entries (at most BatchSortSize) will not.
// At insertion time, the new entry (if not alredy present) is appended to the
// end of the vector. The vector is fully sorted every BatchSortSize insertions.
// The lazy-sort is to amortize the std::sort() cost. BatchSortSize is a
// tradeoff between sorting frequency and linear scans length.
// At query time, he Get() method performs a binary search on the first part and
// a linear scan on the second one.

// Performance characteristics.
// For smaller insertions (up to ~1000 entries), it outperforms
// both std::set<int> and std::unordered_set<int> by 3x-5x, with less pressure
// on the allocator.
// it is always faster than std::set<int>.
// unordered_set<int> becomes faster with more than 1k insertions.
// unordered_set, however, it's less memory efficient and is full of dark
// corners (see chromium's base/containers/README.md).
// See int_set_benchmark.cc and the charts in go/perfetto-int-set-benchmark.

namespace perfetto {
namespace base {

// The BatchSortSize is only for the parametrized benchmark, don't touch it
// unless you have a valid reason to.
// 32 seems to be the sweet spot that works both with small and large datasets.
// See linked benchmark.
template <typename T, size_t BatchSortSize = 32>
class FlatSet {
 public:
  using value_type = T;
  using const_pointer = const T*;
  using iterator = typename std::vector<T>::iterator;
  using const_iterator = typename std::vector<T>::const_iterator;

  FlatSet() = default;

  // Mainly for tests. Deliberately not marked as "expicit".
  FlatSet(std::initializer_list<T> initial) : entries_(initial) { sort(); }

  const_iterator find(T value) const {
    // First lookup in the sorted part.
    const auto sort_end = entries_.begin() + static_cast<ssize_t>(sorted_size_);
    auto it = std::lower_bound(entries_.begin(), sort_end, value);
    if (it != sort_end && *it == value)
      return it;

    // Then do a linear scan on the non-sorted part.
    const auto entries_end = entries_.end();  // Cache it, aliasing is hard.
    it = std::find(sort_end, entries_end, value);
    if (it != entries_end)
      return it;

    return entries_end;
  }

  size_t count(T value) const { return find(value) == entries_.end() ? 0 : 1; }

  void insert(T value) {
    if (count(value))
      return;  // Already set.
    entries_.emplace_back(value);
    if (entries_.size() - sorted_size_ > BatchSortSize)
      sort();
  }

  size_t erase(T value) {
    auto it = find(value);
    if (it == entries_.end())
      return 0;

    if (std::distance(entries_.cbegin(), it) <
        static_cast<ssize_t>(sorted_size_)) {
      sorted_size_--;
    }

    entries_.erase(it);
    return 1;
  }

  void clear() {
    entries_.clear();
    sorted_size_ = 0;
  }

  bool empty() const { return entries_.empty(); }
  void reserve(size_t n) { entries_.reserve(n); }
  size_t size() const { return entries_.size(); }
  const_iterator begin() const { return entries_.begin(); }
  const_iterator end() const { return entries_.end(); }

  void sort() {
    std::sort(entries_.begin(), entries_.end());
    sorted_size_ = entries_.size();
  }

 private:
  std::vector<T> entries_;
  size_t sorted_size_ = 0;  // Always <= entries.size().
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FLAT_SET_H_
