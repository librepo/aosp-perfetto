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

#include <cstdint>
#include <string>

#include "src/base/test/utils.h"
#include "test/gtest_and_gmock.h"
#include "timeline.h"

namespace perfetto::trace_redaction {
namespace {

constexpr int32_t pid = 12;
constexpr int32_t ppid = 24;

constexpr uint64_t ts_split = 8000;

class TimelineUnitTest : public testing::Test {};

TEST_F(TimelineUnitTest, FirstSpanForPidIsUnbounded) {
  Timeline timeline;

  const auto* span = timeline.Open(pid, ppid, std::nullopt, 0, std::nullopt);
  ASSERT_NE(span, nullptr);
  ASSERT_FALSE(span->start_.has_value());
  ASSERT_FALSE(span->end_.has_value());
}

TEST_F(TimelineUnitTest, CloseSetsEndBound) {
  Timeline timeline;

  const auto* original_span =
      timeline.Open(pid, ppid, std::nullopt, 0, std::nullopt);
  ASSERT_NE(original_span, nullptr);
  ASSERT_FALSE(original_span->end_.has_value());

  const auto* updated_span = timeline.Close(ts_split, pid);
  ASSERT_NE(updated_span, nullptr);
  ASSERT_TRUE(updated_span->end_.has_value());
  ASSERT_EQ(updated_span->end_, ts_split);
}

// When an event time is provided, the event time should be used.
TEST_F(TimelineUnitTest, EventTimeOverridesPacketTime) {
  Timeline timeline;

  const auto* span = timeline.Open(pid, ppid, std::nullopt, 0, ts_split);
  ASSERT_NE(span, nullptr);
  ASSERT_EQ(span->start_, ts_split);
}

// If two back-to-back Open() calls share the same pid and ppid values, the
// second Open() call should be ignored.
TEST_F(TimelineUnitTest, IgnoresUpdatesWithMatchingPidAndPpid) {
  Timeline timeline;

  // The second open will attempt to supply a start time. This will be ignored.
  timeline.Open(pid, ppid, std::nullopt, 0, std::nullopt);
  timeline.Open(pid, ppid, std::nullopt, 0, ts_split);

  const auto span_a = timeline.QueryPid(ts_split - 1, pid);
  ASSERT_TRUE(span_a.has_value());
  ASSERT_FALSE(span_a->start_.has_value());
  ASSERT_FALSE(span_a->end_.has_value());

  const auto span_b = timeline.QueryPid(ts_split + 1, pid);
  ASSERT_TRUE(span_b.has_value());
  ASSERT_FALSE(span_b->start_.has_value());
  ASSERT_FALSE(span_b->end_.has_value());
}

// If two open calls occur without a close call between them, the new open call
// should cut the old span off and create a new span (as if open+close+open was
// called).
TEST_F(TimelineUnitTest, OpenCallCanCutOffOldOpen) {
  Timeline timeline;

  // ... ---[A]---|---[B]---|---[C]--- ...
  timeline.Open(pid, 0, std::nullopt, 0, std::nullopt);
  timeline.Open(pid, 1, std::nullopt, 5, std::nullopt);
  timeline.Open(pid, 2, std::nullopt, 10, std::nullopt);

  auto span_a = timeline.QueryPid(2, pid);
  ASSERT_TRUE(span_a.has_value());
  ASSERT_EQ(span_a->ppid_, 0);
  ASSERT_FALSE(span_a->start_.has_value());
  ASSERT_TRUE(span_a->end_.has_value());
  ASSERT_EQ(span_a->end_, 5);

  auto span_b = timeline.QueryPid(7, pid);
  ASSERT_TRUE(span_b.has_value());
  ASSERT_EQ(span_b->ppid_, 1);
  ASSERT_TRUE(span_b->start_.has_value());
  ASSERT_EQ(span_b->start_, 5);
  ASSERT_TRUE(span_b->end_.has_value());
  ASSERT_EQ(span_b->end_, 10);

  auto span_c = timeline.QueryPid(12, pid);
  ASSERT_TRUE(span_c.has_value());
  ASSERT_EQ(span_c->ppid_, 2);
  ASSERT_TRUE(span_c->start_.has_value());
  ASSERT_EQ(span_c->start_, 10);
  ASSERT_FALSE(span_c->end_.has_value());
}

TEST_F(TimelineUnitTest, CanFindUnboundedPidBeforeClose) {
  Timeline timeline;
  timeline.Open(pid, ppid, std::nullopt, 0, std::nullopt);

  const auto result = timeline.QueryPid(ts_split, pid);
  ASSERT_TRUE(result.has_value());
  ASSERT_EQ(result->pid_, pid);
}

TEST_F(TimelineUnitTest, FindsAndRespectsStartBoundBeforeClose) {
  // When building the timeline, `start` must be passed as the event time to
  // override the "first instaces has open left bounds) rule.
  Timeline timeline;
  timeline.Open(pid, ppid, std::nullopt, ts_split, ts_split);

  const auto left = timeline.QueryPid(ts_split - 1, pid);
  ASSERT_FALSE(left.has_value());

  const auto spot_on = timeline.QueryPid(ts_split, pid);
  ASSERT_TRUE(spot_on.has_value());
  ASSERT_EQ(spot_on->pid_, pid);

  const auto right = timeline.QueryPid(ts_split + 1, pid);
  ASSERT_TRUE(right.has_value());
  ASSERT_EQ(right->pid_, pid);
}

TEST_F(TimelineUnitTest, CanFindUnboundedPidAfterClose) {
  // No start time. No end time.
  Timeline timeline;
  timeline.Open(pid, ppid, std::nullopt, 0, std::nullopt);
  timeline.Close(ts_split, pid);

  const auto result = timeline.QueryPid(ts_split, pid);
  ASSERT_TRUE(result.has_value());
  ASSERT_EQ(result->pid_, pid);
}

TEST_F(TimelineUnitTest, FindsAndRespectsStartAndEndBounds) {
  constexpr uint64_t start = ts_split - 1000;
  constexpr uint64_t end = ts_split + 1000;

  // When building the timeline, `start` must be passed as the event time to
  // override the "first instaces has open left bounds) rule.
  Timeline timeline;
  timeline.Open(pid, ppid, std::nullopt, start, start);
  timeline.Close(end, pid);

  const auto left = timeline.QueryPid(start - 1, pid);
  ASSERT_FALSE(left.has_value());

  const auto spot_on = timeline.QueryPid(ts_split, pid);
  ASSERT_TRUE(spot_on.has_value());
  ASSERT_EQ(spot_on->pid_, pid);

  const auto right = timeline.QueryPid(end + 1, pid);
  ASSERT_FALSE(right.has_value());
}

TEST_F(TimelineUnitTest, UsesTimeToResolvePidConflicts) {
  // Because the pid will be the same, the ppid will be used to determine which
  // process is being referenced.
  constexpr int32_t pid_a_ppid = pid * 10 + 1;
  constexpr int32_t pid_b_ppid = pid * 10 + 2;

  // Create even spacing between all spans.
  //
  // [-----[ ppid A ]-----]           [-----[ ppid B ]-----]
  constexpr uint64_t pid_a_start = 0;
  constexpr uint64_t pid_a_mid = 500;
  constexpr uint64_t pid_a_end = 1000;

  constexpr uint64_t no_pids = 1500;

  constexpr uint64_t pid_b_start = 2000;
  constexpr uint64_t pid_b_mid = 2500;
  constexpr uint64_t pid_b_end = 3000;

  // At the very least, event id must be used for the second span to force a
  // gap between the two spans. Otherwise it will be placed right after the
  // first span.
  Timeline timeline;
  timeline.Open(pid, pid_a_ppid, std::nullopt, pid_a_start, pid_a_start);
  timeline.Close(pid_a_end, pid);
  timeline.Open(pid, pid_b_ppid, std::nullopt, pid_b_start, pid_b_start);
  timeline.Close(pid_b_end, pid);

  const auto found_pid_a = timeline.QueryPid(pid_a_mid, pid);
  ASSERT_TRUE(found_pid_a.has_value());
  ASSERT_EQ(found_pid_a->ppid_, pid_a_ppid);

  const auto found_nothing = timeline.QueryPid(no_pids, pid);
  ASSERT_FALSE(found_nothing.has_value());

  const auto found_pid_b = timeline.QueryPid(pid_b_mid, pid);
  ASSERT_TRUE(found_pid_b.has_value());
  ASSERT_EQ(found_pid_b->ppid_, pid_b_ppid);
}

}  // namespace
}  // namespace perfetto::trace_redaction
