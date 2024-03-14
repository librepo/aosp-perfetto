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

#include "src/trace_redaction/timeline.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

namespace {

class TestParams {
 public:
  TestParams(uint64_t ts, int32_t pid, uint64_t uid)
      : ts_(ts), pid_(pid), uid_(uid) {}

  uint64_t ts() const { return ts_; }
  int32_t pid() const { return pid_; }
  uint64_t uid() const { return uid_; }

 private:
  uint64_t ts_;
  int32_t pid_;
  uint64_t uid_;
};

constexpr uint64_t kTimeA = 0;
constexpr uint64_t kTimeB = 10;
constexpr uint64_t kTimeC = 20;
constexpr uint64_t kTimeD = 30;
constexpr uint64_t kTimeE = 40;
constexpr uint64_t kTimeF = 50;
constexpr uint64_t kTimeG = 60;

constexpr int32_t kPidA = 1;
constexpr int32_t kPidB = 2;
// constexpr int32_t kPidC = 3;
// constexpr int32_t kPidD = 4;

constexpr uint64_t kNoPackage = 0;

constexpr int32_t kUidA = 98;
constexpr int32_t kUidB = 99;

}  // namespace

class TimelineOpenAndCloseSingleEventsTest
    : public testing::Test,
      public testing::WithParamInterface<TestParams> {
 protected:
  Timeline timeline_;
};

TEST_P(TimelineOpenAndCloseSingleEventsTest, PidsEndOnClose) {
  auto params = GetParam();

  timeline_.AppendOpen(kTimeB, kUidA, kPidA, kPidB);
  timeline_.AppendClose(kTimeD, kPidB);

  timeline_.Seal();

  auto slice = timeline_.Search(params.ts(), params.pid());
  ASSERT_EQ(slice.pid, params.pid());
  ASSERT_EQ(slice.uid, params.uid());
}

INSTANTIATE_TEST_SUITE_P(AcrossWholeTimeline,
                         TimelineOpenAndCloseSingleEventsTest,
                         testing::Values(
                             // No UID found before opening event.
                             TestParams(kTimeA, kPidB, kNoPackage),

                             // UID found when opening event starts.
                             TestParams(kTimeB, kPidB, kUidA),

                             // UID found between opening and close events.
                             TestParams(kTimeC, kPidB, kUidA),

                             // UID is no longer found at the close event.
                             TestParams(kTimeD, kPidB, kNoPackage),

                             // UID is no longer found after the close event.
                             TestParams(kTimeE, kPidB, kNoPackage)));

class TimelineOpenAfterOpenTest
    : public testing::Test,
      public testing::WithParamInterface<TestParams> {
 protected:
  Timeline timeline_;
};

// |--- PID B (PPID A) --- >
//                          |--- PID C (PPID A) --- >
TEST_P(TimelineOpenAfterOpenTest, FindsUid) {
  auto params = GetParam();

  timeline_.AppendOpen(kTimeB, kUidA, 0, kPidA);
  timeline_.AppendOpen(kTimeD, kUidB, 0, kPidA);

  timeline_.Seal();

  auto slice = timeline_.Search(params.ts(), params.pid());
  ASSERT_EQ(slice.pid, params.pid());
  ASSERT_EQ(slice.uid, params.uid());
}

INSTANTIATE_TEST_SUITE_P(AcrossWholeTimeline,
                         TimelineOpenAfterOpenTest,
                         testing::Values(TestParams(kTimeA, kPidA, kNoPackage),
                                         TestParams(kTimeB, kPidA, kUidA),
                                         TestParams(kTimeC, kPidA, kUidA),
                                         TestParams(kTimeD, kPidA, kUidB),
                                         TestParams(kTimeE, kPidA, kUidB)));

class TimelineOverlappingRangesTest
    : public testing::Test,
      public testing::WithParamInterface<TestParams> {
 protected:
  Timeline timeline_;
};

TEST_P(TimelineOverlappingRangesTest, FindsUid) {
  auto params = GetParam();

  // |----- PID_A -----|
  //          |----- PID_B -----|
  timeline_.AppendOpen(kTimeA, kUidA, 0, kPidA);
  timeline_.AppendOpen(kTimeC, kUidB, 0, kPidB);
  timeline_.AppendClose(kTimeE, kPidA);
  timeline_.AppendClose(kTimeG, kPidB);

  timeline_.Seal();

  auto slice = timeline_.Search(params.ts(), params.pid());
  ASSERT_EQ(slice.pid, params.pid());
  ASSERT_EQ(slice.uid, params.uid());
}

INSTANTIATE_TEST_SUITE_P(AcrossWholeTimeline,
                         TimelineOverlappingRangesTest,
                         testing::Values(
                             // When pid A starts and before pid B starts.
                             TestParams(kTimeA, kPidA, kUidA),
                             TestParams(kTimeA, kPidB, kNoPackage),

                             // After pid A starts and before pid B starts.
                             TestParams(kTimeB, kPidA, kUidA),
                             TestParams(kTimeB, kPidB, kNoPackage),

                             // After pid A starts and when pid B starts.
                             TestParams(kTimeC, kPidA, kUidA),
                             TestParams(kTimeC, kPidB, kUidB),

                             // After pid A and pid starts.
                             TestParams(kTimeD, kPidA, kUidA),
                             TestParams(kTimeD, kPidB, kUidB),

                             // When pid A closes but before pid B closes.
                             TestParams(kTimeE, kPidA, kNoPackage),
                             TestParams(kTimeE, kPidB, kUidB),

                             // After pid A closes but before pid B closes.
                             TestParams(kTimeF, kPidA, kNoPackage),
                             TestParams(kTimeF, kPidB, kUidB),

                             // After pid A closes and when pid B closes.
                             TestParams(kTimeG, kPidA, kNoPackage),
                             TestParams(kTimeG, kPidB, kNoPackage)));

class TimelineParentChildRelationshipTest
    : public testing::Test,
      public testing::WithParamInterface<TestParams> {
 protected:
  Timeline timeline_;
};

TEST_P(TimelineParentChildRelationshipTest, FindsUid) {
  auto params = GetParam();

  // |------------- PID_A ------------->
  //         |----- PID_B -----|
  timeline_.AppendOpen(kTimeA, kUidA, 0, kPidA);
  timeline_.AppendOpen(kTimeC, kPidA, kPidB);
  timeline_.AppendClose(kTimeE, kPidB);

  timeline_.Seal();

  auto slice = timeline_.Search(params.ts(), params.pid());
  ASSERT_EQ(slice.pid, params.pid());
  ASSERT_EQ(slice.uid, params.uid());
}

INSTANTIATE_TEST_SUITE_P(
    AcrossWholeTimeline,
    TimelineParentChildRelationshipTest,
    testing::Values(TestParams(kTimeB, kPidB, kNoPackage),
                    TestParams(kTimeC, kPidB, kUidA),
                    TestParams(kTimeD, kPidB, kUidA),
                    TestParams(kTimeE, kPidB, kNoPackage)));

}  // namespace perfetto::trace_redaction
