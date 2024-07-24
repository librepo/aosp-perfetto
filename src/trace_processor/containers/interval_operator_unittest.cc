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

#include "src/trace_processor/containers/interval_operator.h"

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

inline bool operator==(const Interval& a, const Interval& b) {
  return std::tie(a.start, a.end, a.id) == std::tie(b.start, b.end, b.id);
}

namespace {

using Interval = Interval;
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

// Helper function to create IntervalIntersecter with specified overlapping
// behavior
IntervalIntersecter CreateOperator(const std::vector<Interval>& intervals,
                                   bool are_nonoverlapping) {
  return IntervalIntersecter(intervals,
                             /*use_interval_tree=*/!are_nonoverlapping,
                             /*nonoverlapping=*/are_nonoverlapping);
}

// Overlapping interval tests

TEST(IntervalOperator, Overlapping_Trivial) {
  std::vector<Interval> interval({{10, 20, 5}});
  IntervalIntersecter tree = CreateOperator(interval, false);
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(5, 30, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(5));
}

TEST(IntervalOperator, Overlapping_Simple) {
  auto intervals = CreateIntervals({{0, 10}, {5, 20}, {30, 40}});
  IntervalIntersecter tree = CreateOperator(intervals, false);  // Overlapping
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(4, 30, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(0, 1));
}

TEST(IntervalOperator, Overlapping_IdenticalIntervals) {
  auto intervals = CreateIntervals({{10, 20}, {10, 20}});
  IntervalIntersecter tree = CreateOperator(intervals, false);
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(10, 20, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(0, 1));
}

TEST(IntervalOperator, Overlapping_MultipleOverlapsVariousPositions) {
  auto intervals = CreateIntervals({{5, 15}, {10, 20}, {12, 22}, {25, 35}});
  IntervalIntersecter tree = CreateOperator(intervals, false);

  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(9, 11, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(0, 1));

  overlaps.clear();
  tree.FindOverlaps(13, 21, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(0, 1, 2));

  overlaps.clear();
  tree.FindOverlaps(18, 26, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(1, 2, 3));
}

TEST(IntervalOperator, Overlapping_OverlappingEndpoints) {
  auto intervals = CreateIntervals({{10, 20}, {20, 30}});
  IntervalIntersecter tree = CreateOperator(intervals, false);  // Overlapping
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(19, 21, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(0, 1));
}

// Non-overlapping interval tests

TEST(IntervalOperator, NonOverlapping_Trivial) {
  std::vector<Interval> interval({{10, 20, 5}});
  IntervalIntersecter tree = CreateOperator(interval, true);  // Non-overlapping
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(5, 30, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(5));
}

TEST(IntervalOperator, NonOverlapping_Simple) {
  auto intervals =
      CreateIntervals({{0, 10}, {10, 20}, {30, 40}});  // Non-overlapping
  IntervalIntersecter tree = CreateOperator(intervals, true);
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(4, 30, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(0, 1));
}

TEST(IntervalOperator, NonOverlapping_NoOverlaps) {
  auto intervals = CreateIntervals({{10, 20}, {30, 40}});
  IntervalIntersecter tree =
      CreateOperator(intervals, true);  // Non-overlapping
  std::vector<uint32_t> overlaps;

  tree.FindOverlaps(5, 9, overlaps);
  ASSERT_THAT(overlaps, IsEmpty());
  overlaps.clear();

  tree.FindOverlaps(21, 29, overlaps);
  ASSERT_THAT(overlaps, IsEmpty());
  overlaps.clear();

  tree.FindOverlaps(41, 50, overlaps);
  ASSERT_THAT(overlaps, IsEmpty());
}

TEST(IntervalOperator, NonOverlapping_SinglePointOverlap) {
  auto intervals = CreateIntervals({{10, 20}});
  IntervalIntersecter tree =
      CreateOperator(intervals, true);  // Non-overlapping
  std::vector<uint32_t> overlaps;

  tree.FindOverlaps(10, 10, overlaps);
  ASSERT_THAT(overlaps, IsEmpty());

  overlaps.clear();

  tree.FindOverlaps(20, 20, overlaps);
  ASSERT_THAT(overlaps, IsEmpty());
}

TEST(IntervalOperator, NonOverlapping_MultipleIntervals) {
  auto intervals = CreateIntervals(
      {{0, 5}, {5, 10}, {10, 15}, {15, 20}});  // Non-overlapping
  IntervalIntersecter tree = CreateOperator(intervals, true);
  std::vector<uint32_t> overlaps;

  tree.FindOverlaps(3, 17, overlaps);
  ASSERT_THAT(overlaps, UnorderedElementsAre(0, 1, 2, 3));
}

// Stress test (can be used for both overlapping and non-overlapping)

TEST(IntervalOperator, Stress_Overlapping) {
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
  IntervalIntersecter tree = CreateOperator(intervals, false);  // Overlapping
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(periods.front().first, periods.back().first + 1, overlaps);

  EXPECT_EQ(overlaps.size(), kCount);
}

TEST(IntervalOperator, Stress_NonOverlapping) {
  static constexpr size_t kCount = 9249;
  std::minstd_rand0 rng(42);

  std::vector<std::pair<uint32_t, uint32_t>> periods;
  uint32_t prev_max = 0;
  for (uint32_t i = 0; i < kCount; ++i) {
    periods.push_back(
        {prev_max, prev_max + (static_cast<uint32_t>(rng()) % 100)});
    prev_max = periods.back().second;  // Ensure non-overlapping
  }
  auto intervals = CreateIntervals(periods);
  IntervalIntersecter tree =
      CreateOperator(intervals, true);  // Non-overlapping
  std::vector<uint32_t> overlaps;
  tree.FindOverlaps(periods.front().first, periods.back().second, overlaps);

  EXPECT_EQ(overlaps.size(), kCount);
}

}  // namespace
}  // namespace perfetto::trace_processor
