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

#include "src/trace_processor/containers/interval_tree.h"

#include <cstddef>
#include <cstdint>
#include <numeric>
#include <random>
#include <tuple>
#include <utility>
#include <vector>

#include "perfetto/base/compiler.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_processor {

inline bool operator==(const IntervalTree::Interval& a,
                       const IntervalTree::Interval& b) {
  return std::tie(a.start, a.end, a.id) == std::tie(b.start, b.end, b.id);
}

namespace {

using Interval = IntervalTree::Interval;
using testing::IsEmpty;
using testing::UnorderedElementsAre;

std::vector<Interval> CreateIntervals(
    std::vector<std::pair<uint32_t, uint32_t>> periods) {
  std::vector<Interval> res;
  uint32_t id = 0;
  for (auto period : periods) {
    res.push_back({period.first, period.second, id++});
  }
  return res;
}

TEST(IntervalTree, Trivial) {
  base::ignore_result(CreateIntervals({}));
  std::vector<Interval> interval({{10, 20, 5}});
  IntervalTree tree = IntervalTree::CreateFromSorted(interval);

  auto r = tree.Query({5, 30, 0});

  EXPECT_EQ(r.size(), 1u);
  Interval ret{10, 20, 5};
  EXPECT_EQ(r[0], ret);
}

TEST(IntervalTree, Simple) {
  auto intervals = CreateIntervals({{0, 10}, {5, 20}, {30, 40}});
  IntervalTree tree = IntervalTree::CreateFromSorted(intervals);

  Interval query_i{4, 30, 0};
  ASSERT_THAT(tree.Query(query_i),
              UnorderedElementsAre(Interval{4, 10, 0}, Interval{5, 20, 1},
                                   Interval{30, 30, 2}));
}

TEST(IntervalTree, InstantOverlap) {
  auto intervals = CreateIntervals({{0, 10}});
  IntervalTree tree = IntervalTree::CreateFromSorted(intervals);

  ASSERT_THAT(tree.Query({10, 20, 5}), IsEmpty());
}

TEST(IntervalTree, Stress) {
  static constexpr size_t kCount = 9249;
  std::minstd_rand0 rng(42);

  std::vector<std::pair<uint32_t, uint32_t>> periods;
  uint32_t prev_max = 0;
  for (uint32_t i = 0; i < kCount; ++i) {
    prev_max += static_cast<uint32_t>(rng()) % 100;
    periods.push_back(
        {prev_max, prev_max + (static_cast<uint32_t>(rng()) % 100)});
  }
  auto intervals = CreateIntervals(periods);
  Interval query_i{periods.front().first, periods.back().first + 1, 5};
  IntervalTree tree(intervals);

  std::vector<Interval> r = tree.Query(query_i);
  EXPECT_EQ(r.size(), kCount);
}

}  // namespace
}  // namespace perfetto::trace_processor
