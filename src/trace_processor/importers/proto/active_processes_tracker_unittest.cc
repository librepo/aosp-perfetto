/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/trace_processor/importers/proto/active_processes_tracker.h"

#include "perfetto/base/logging.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {

static bool operator==(const ProcessWithDataLoss& lhs,
                       const ProcessWithDataLoss& rhs) {
  return lhs.pid == rhs.pid && lhs.reliable_from == rhs.reliable_from;
}

namespace {

using ::testing::IsEmpty;
using ::testing::UnorderedElementsAre;

constexpr int64_t kNanosecondsInSecond = 1000 * 1000 * 1000;

TEST(ActiveProcessesTrackerTest, NoMetadataAndNoDescriptors) {
  // No metadata and no descriptor = no processes are missing.
  ActiveProcessesTracker tracker;
  EXPECT_THAT(tracker.GetProcessesWithDataLoss(), IsEmpty());
}

TEST(ActiveProcessesTrackerTest, NoDescriptors) {
  ActiveProcessesTracker tracker;
  tracker.AddActiveProcessMetadata(/*pid=*/1, /*timestamp=*/10);
  tracker.AddActiveProcessMetadata(/*pid=*/2, /*timestamp=*/10);
  EXPECT_THAT(tracker.GetProcessesWithDataLoss(),
              UnorderedElementsAre(ProcessWithDataLoss{1, base::nullopt},
                                   ProcessWithDataLoss{2, base::nullopt}));
}

TEST(ActiveProcessesTrackerTest, InexactMatch) {
  ActiveProcessesTracker tracker;
  tracker.AddActiveProcessMetadata(/*pid=*/1,
                                   /*timestamp=*/10 * kNanosecondsInSecond);
  tracker.AddActiveProcessMetadata(/*pid=*/1,
                                   /*timestamp=*/15 * kNanosecondsInSecond);
  tracker.AddProcessDescriptor(
      /*pid=*/1, /*timestamp=*/10 * kNanosecondsInSecond - 200 * 1000 * 1000);
  tracker.AddProcessDescriptor(
      /*pid=*/1, /*timestamp=*/15 * kNanosecondsInSecond + 200 * 1000 * 1000);
  EXPECT_THAT(tracker.GetProcessesWithDataLoss(), IsEmpty());
}

TEST(ActiveProcessesTrackerTest, InexactMatchTooBigDiff) {
  ActiveProcessesTracker tracker;
  tracker.AddActiveProcessMetadata(/*pid=*/1,
                                   /*timestamp=*/10 * kNanosecondsInSecond);
  tracker.AddActiveProcessMetadata(/*pid=*/1,
                                   /*timestamp=*/15 * kNanosecondsInSecond);
  tracker.AddProcessDescriptor(
      /*pid=*/1,
      /*timestamp=*/10 * kNanosecondsInSecond - 200 * 1000 * 1000 - 1);
  tracker.AddProcessDescriptor(
      /*pid=*/1,
      /*timestamp=*/15 * kNanosecondsInSecond + 200 * 1000 * 1000 + 1);
  EXPECT_THAT(tracker.GetProcessesWithDataLoss(),
              UnorderedElementsAre(ProcessWithDataLoss{
                  1, 15 * kNanosecondsInSecond + 200 * 1000 * 1000 + 1}));
}

TEST(ActiveProcessesTrackerTest, ExtraDescriptor) {
  // There're more descriptors than metadata packets - this is OK.
  ActiveProcessesTracker tracker;
  tracker.AddActiveProcessMetadata(/*pid=*/1,
                                   /*timestamp=*/15 * kNanosecondsInSecond);
  tracker.AddProcessDescriptor(/*pid=*/1,
                               /*timestamp=*/10 * kNanosecondsInSecond);
  tracker.AddProcessDescriptor(/*pid=*/1,
                               /*timestamp=*/15 * kNanosecondsInSecond);
  EXPECT_THAT(tracker.GetProcessesWithDataLoss(), IsEmpty());
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
