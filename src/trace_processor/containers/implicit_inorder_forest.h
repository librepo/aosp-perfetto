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

#ifndef SRC_TRACE_PROCESSOR_CONTAINERS_IMPLICIT_INORDER_FOREST_H_
#define SRC_TRACE_PROCESSOR_CONTAINERS_IMPLICIT_INORDER_FOREST_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace perfetto::trace_processor {

template <typename Aggregate>
class ImplicitInorderForest {
 public:
  using Value = typename Aggregate::Value;
  struct Iterable {
    Value v;
    alignas(Value) std::array<char, sizeof(Value)> opaque;
  };

  void Push(Value v) {
    values_.push_back(v);

    size_t len = values_.size();
    auto levels_to_index = static_cast<uint32_t>(__builtin_ctzl(~len)) - 1;

    size_t cur = len - 1;
    for (uint32_t level = 0; level < levels_to_index; ++level) {
      size_t prev_higher_level = cur - (1 << level);
      values_[prev_higher_level] =
          Aggregate::Combine(values_[prev_higher_level], values_[cur]);
      cur = prev_higher_level;
    }
    values_.push_back(values_[len - (1 << levels_to_index)]);
  }

  std::optional<Value> Query(size_t outer_start, size_t outer_end) const {
    size_t start_idx = outer_start * 2;
    size_t end_idx = outer_end * 2;

    auto left_child_at = [](size_t node, size_t level) {
      // every even power of two block at each level is on the left
      return ((node >> level) & 1) == 0;
    };
    auto skip = [](size_t level) {
      // lvl 0 skips self and agg node next to it, steps up by powers of 2
      return 2ul << level;
    };
    auto agg_node = [](size_t node, size_t level) {
      // lvl 0 is us+0, lvl 1 is us+1, steps by power of 2
      return node + (1 << level) - 1;
    };

    std::optional<Value> combined{};
    while (start_idx < end_idx) {
      uint32_t up_level = 1;
      while (left_child_at(start_idx, up_level) &&
             start_idx + skip(up_level) <= end_idx) {
        up_level += 1;
      }
      uint32_t level = up_level - 1;
      combined =
          Aggregate::Combine(combined, values_[agg_node(start_idx, level)]);
      start_idx += skip(level);
    }
    return combined;
  }

  const Iterable* begin() const {
    return reinterpret_cast<const Iterable*>(values_.data());
  }
  const Iterable* end() const {
    return reinterpret_cast<const Iterable*>(values_.data() + values_.size());
  }

 private:
  std::vector<Value> values_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_CONTAINERS_IMPLICIT_INORDER_FOREST_H_
