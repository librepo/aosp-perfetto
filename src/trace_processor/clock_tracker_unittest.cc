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

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "src/trace_processor/clock_tracker.h"
#include "perfetto/ext/base/optional.h"
#include "src/trace_processor/trace_processor_context.h"
#include "src/trace_processor/trace_storage.h"

#include "perfetto/trace/clock_snapshot.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace {

using ::testing::NiceMock;
using Clock = protos::pbzero::ClockSnapshot::Clock;

class MockTraceStorage : public TraceStorage {
 public:
  MockTraceStorage() : TraceStorage() {}
};

TEST(ClockTrackerTest, ClockDomainConversions) {
  TraceProcessorContext context;
  context.storage.reset(new NiceMock<MockTraceStorage>());
  ClockTracker ct(&context);

  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 0), base::nullopt);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 10);
  ct.Append(Clock::BOOTTIME, 10010);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 20);
  ct.Append(Clock::BOOTTIME, 20220);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 30);
  ct.Append(Clock::BOOTTIME, 30030);

  ct.NewSnapshot();
  ct.Append(Clock::MONOTONIC, 1000);
  ct.Append(Clock::BOOTTIME, 100000);

  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 0), 10000);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 1), 10001);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 9), 10009);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 10), 10010);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 11), 10011);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 19), 10019);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 20), 20220);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 21), 20221);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 29), 20229);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 30), 30030);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 40), 30040);

  EXPECT_EQ(ct.ToTraceTime(Clock::MONOTONIC, 0), 100000 - 1000);
  EXPECT_EQ(ct.ToTraceTime(Clock::MONOTONIC, 999), 100000 - 1);
  EXPECT_EQ(ct.ToTraceTime(Clock::MONOTONIC, 1000), 100000);
  EXPECT_EQ(ct.ToTraceTime(Clock::MONOTONIC, 1e6),
            static_cast<int64_t>(100000 - 1000 + 1e6));
}

TEST(ClockTrackerTest, RealTimeClockMovingBackwards) {
  TraceProcessorContext context;
  ClockTracker ct(&context);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 10);
  ct.Append(Clock::BOOTTIME, 10010);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 20);
  ct.Append(Clock::BOOTTIME, 10020);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 40);
  ct.Append(Clock::BOOTTIME, 30040);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 30);
  ct.Append(Clock::BOOTTIME, 40030);

  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 11), 10011);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 29), 10029);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 30), 40030);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 40), 40040);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 50);
  ct.Append(Clock::BOOTTIME, 50000);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 55), 50005);

  ct.NewSnapshot();
  ct.Append(Clock::REALTIME, 11);
  ct.Append(Clock::BOOTTIME, 60011);
  EXPECT_EQ(ct.ToTraceTime(Clock::REALTIME, 20), 60020);
}

// Simulate the following scenario:
// MONOTONIC = MONOTONIC_COARSE + 10
// BOOTTIME = MONOTONIC + 1000 (until T=200)
// BOOTTIME = MONOTONIC + 2000 (from T=200)
// Then resolve MONOTONIC_COARSE. This requires a two-level resolution:
// MONOTONIC_COARSE -> MONOTONIC -> BOOTTIME.
TEST(ClockTrackerTest, ChainedResolution) {
  TraceProcessorContext context;
  ClockTracker ct(&context);

  ct.NewSnapshot();
  ct.Append(Clock::MONOTONIC_COARSE, 1);
  ct.Append(Clock::MONOTONIC, 11);

  ct.NewSnapshot();
  ct.Append(Clock::MONOTONIC, 100);
  ct.Append(Clock::BOOTTIME, 1100);

  ct.NewSnapshot();
  ct.Append(Clock::MONOTONIC, 200);
  ct.Append(Clock::BOOTTIME, 2200);

  // TODO this breaks. DNS.
  // EXPECT_EQ(ct.ToTraceTime(Clock::MONOTONIC, 100, Clock::MONOTONIC_COARSE), 90);
  // EXPECT_EQ(ct.ToTraceTime(Clock::MONOTONIC_COARSE, 20, Clock::MONOTONIC), 30);

  // MONOTONIC_COARSE@100 == MONOTONIC@110 == BOOTTIME@1100.
  EXPECT_EQ(ct.ToTraceTime(Clock::MONOTONIC, 110), 1110);
  EXPECT_EQ(*ct.ToTraceTime(Clock::MONOTONIC_COARSE, 100), 100 + 10 + 1000);
  EXPECT_EQ(*ct.ToTraceTime(Clock::MONOTONIC_COARSE, 202), 202 + 10 + 2000);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
