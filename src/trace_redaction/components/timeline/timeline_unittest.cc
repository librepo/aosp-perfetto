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

#include "src/trace_redaction/components/timeline/timeline.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

TEST(Timeline, CanFindSoloPidWithOpenBound) {
  const int32_t pid = 720;
  const int32_t ppid = 0;
  const int32_t uid = 12;
  const std::string name = "some process";
  const uint64_t start = 1200;
  const auto no_end = std::nullopt;

  Timeline timeline({Timeline::Row(pid, ppid, uid, name, start, no_end)});

  auto not_found_before_start = timeline.Find(pid, start - 100);
  ASSERT_FALSE(not_found_before_start.has_value());

  auto find_at_start = timeline.Find(pid, start);
  ASSERT_TRUE(find_at_start.has_value());

  auto found_after_start = timeline.Find(pid, start + 100);
  ASSERT_TRUE(found_after_start.has_value());
}

TEST(Timeline, CanFindSoloPidWithClosedBound) {
  const int32_t pid = 720;
  const int32_t ppid = 0;
  const int32_t uid = 12;
  const std::string name = "some process";
  const uint64_t start = 1200;
  const uint64_t end = 1600;

  Timeline timeline({Timeline::Row(pid, ppid, uid, name, start, end)});

  auto not_found_before_start = timeline.Find(pid, start - 100);
  ASSERT_FALSE(not_found_before_start.has_value());

  auto found_at_start = timeline.Find(pid, start);
  ASSERT_TRUE(found_at_start.has_value());

  auto found_between_start_and_end =
      timeline.Find(pid, start + (end - start) / 2);
  ASSERT_TRUE(found_between_start_and_end.has_value());

  auto found_at_end = timeline.Find(pid, end);
  ASSERT_TRUE(found_at_end.has_value());

  auto not_found_end = timeline.Find(pid, end + 100);
  ASSERT_FALSE(not_found_end.has_value());
}

TEST(Timeline, CanFindPidAmongstOtherPids) {
  // TABLE: PID PPID UID NAME START END
  Timeline timeline({Timeline::Row(1, 0, 0, "1", 0, 1500),
                     Timeline::Row(2, 0, 0, "2", 1000, 2500),
                     Timeline::Row(3, 0, 0, "3", 2000, 3500),
                     Timeline::Row(4, 0, 0, "4", 3000, 4500),
                     Timeline::Row(5, 0, 0, "5", 4000, 5500)});

  auto find_1 = timeline.Find(1, 500);
  ASSERT_TRUE(find_1.has_value());
  ASSERT_EQ(find_1->pid(), 1);

  auto find_2 = timeline.Find(2, 1500);
  ASSERT_TRUE(find_2.has_value());
  ASSERT_EQ(find_2->pid(), 2);

  auto find_3 = timeline.Find(3, 2500);
  ASSERT_TRUE(find_3.has_value());
  ASSERT_EQ(find_3->pid(), 3);

  auto find_4 = timeline.Find(4, 3500);
  ASSERT_TRUE(find_4.has_value());
  ASSERT_EQ(find_4->pid(), 4);

  auto find_5 = timeline.Find(5, 4500);
  ASSERT_TRUE(find_5.has_value());
  ASSERT_EQ(find_5->pid(), 5);
}

TEST(Timeline, CanFindCorrectPidWhenPidIsReused) {
  const int32_t pid = 720;
  const int32_t ppid = 0;
  const int32_t uid = 12;

  const std::string left_name = "left";
  const uint64_t left_start = 500;
  const uint64_t left_end = 1500;

  const std::string right_name = "right";
  const uint64_t right_start = 2500;
  const uint64_t right_end = 3000;

  Timeline timeline(
      {Timeline::Row(pid, ppid, uid, left_name, left_start, left_end),
       Timeline::Row(pid, ppid, uid, right_name, right_start, right_end)});

  auto left = timeline.Find(pid, 1000);
  ASSERT_TRUE(left.has_value());
  ASSERT_EQ(left->name(), left_name);

  auto middle = timeline.Find(pid, 2000);
  ASSERT_FALSE(middle.has_value());

  auto right = timeline.Find(pid, 3000);
  ASSERT_TRUE(right.has_value());
  ASSERT_EQ(right->name(), right_name);
}

}  // namespace perfetto::trace_redaction
