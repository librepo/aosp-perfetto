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

#include "src/trace_redaction/filter_sched_waking_events.h"
#include "src/base/test/status_matchers.h"
#include "test/gtest_and_gmock.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/sched.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {
namespace {
constexpr int32_t kPackageUid = 1;

constexpr uint64_t kHalfStep = 500;
constexpr uint64_t kFullStep = kHalfStep * 2;

constexpr uint32_t kCpuA = 1;
constexpr uint32_t kCpuB = 2;

constexpr int32_t kPidA = 1;
constexpr int32_t kPidB = 2;
constexpr int32_t kPidC = 3;

template <int32_t keep_this_pid>
class KeepFixedWakee : public FilterSchedWakingEvents::Filter {
  bool Includes(const Context&, uint64_t, int32_t wakee) const override {
    return wakee == keep_this_pid;
  }
};

}  // namespace

class FilterSchedWakingEventsTest : public testing::Test {
 protected:
  void SetUp() {
    context_.package_uid = kPackageUid;

    // FilterSchedWakingEvents expects a timeline because most
    // FilterSchedWakingEvents::Filter filters will need one. However, the
    // filter used in this test doesn't require one.
    context_.timeline = std::make_unique<ProcessThreadTimeline>();
  }

  Context context_;
  FilterSchedWakingEvents transform_;
};

TEST_F(FilterSchedWakingEventsTest, ReturnsErrorForNullPacket) {
  // Don't use context_. These tests will use invalid contexts.
  Context context;
  context.package_uid = kPackageUid;
  context.timeline = std::make_unique<ProcessThreadTimeline>();

  ASSERT_FALSE(transform_.Transform(context, nullptr).ok());
}

TEST_F(FilterSchedWakingEventsTest, ReturnsErrorForEmptyPacket) {
  // Don't use context_. These tests will use invalid contexts.
  Context context;
  context.package_uid = kPackageUid;
  context.timeline = std::make_unique<ProcessThreadTimeline>();

  std::string packet_str = "";

  ASSERT_FALSE(transform_.Transform(context, &packet_str).ok());
}

TEST_F(FilterSchedWakingEventsTest, ReturnsErrorForNoTimeline) {
  // Don't use context_. These tests will use invalid contexts.
  Context context;
  context.package_uid = kPackageUid;

  protos::gen::TracePacket packet;
  std::string packet_str = packet.SerializeAsString();

  ASSERT_FALSE(transform_.Transform(context, &packet_str).ok());
}

TEST_F(FilterSchedWakingEventsTest, ReturnsErrorForMissingPackage) {
  // Don't use context_. These tests will use invalid contexts.
  Context context;
  context.timeline = std::make_unique<ProcessThreadTimeline>();

  protos::gen::TracePacket packet;
  std::string packet_str = packet.SerializeAsString();

  ASSERT_FALSE(transform_.Transform(context, &packet_str).ok());
}

// Builds a simple ftrace bundle that contains two ftrace events:
//
//  - Pid A wakes up pid B
//  - Pid A wakes up pid C
//
// Because the filter will only keep events where pid is being waked, only the
// first of the two events should remain.
TEST_F(FilterSchedWakingEventsTest, FiltersFtraceEvents) {
  transform_.emplace<KeepFixedWakee<kPidB>>();

  protos::gen::TracePacket packet_builder;
  packet_builder.mutable_ftrace_events()->set_cpu(kCpuA);

  {
    auto* event = packet_builder.mutable_ftrace_events()->add_event();
    event->set_timestamp(kHalfStep);
    event->set_pid(kPidA);
    auto* waking = event->mutable_sched_waking();
    waking->set_pid(kPidB);
    waking->set_target_cpu(kCpuB);
  }

  {
    auto* event = packet_builder.mutable_ftrace_events()->add_event();
    event->set_timestamp(kFullStep + kHalfStep);
    event->set_pid(kPidA);
    auto* waking = event->mutable_sched_waking();
    waking->set_pid(kPidC);
    waking->set_target_cpu(kCpuB);
  }

  auto bytes = packet_builder.SerializeAsString();
  ASSERT_OK(transform_.Transform(context_, &bytes));

  protos::gen::TracePacket packet;
  packet.ParseFromString(bytes);

  ASSERT_TRUE(packet.has_ftrace_events());
  ASSERT_TRUE(packet.ftrace_events().event_size());
  const auto& events = packet.ftrace_events().event();

  ASSERT_TRUE(events.at(0).has_sched_waking());
  ASSERT_EQ(events.at(0).sched_waking().pid(), kPidB);
}

// Builds a simple ftrace bundle that contains two ftrace events:
//
//  - Pid A wakes up pid B
//  - Pid A wakes up pid C
//
// Because compact sched uses associative arrays, the data will look like:
//
//  - Time | PID   | CPU   | *
//    -----+-------+-------+---
//    0.5  | kPidB | kCpuB |
//    1.5  | kPidC | kCpuB |
//
// Because the filter will only keep events where pid is being waked, only the
// first of the two events should remain.
TEST_F(FilterSchedWakingEventsTest, FilterCompactSched) {
  transform_.emplace<KeepFixedWakee<kPidC>>();

  protos::gen::TracePacket packet_builder;
  packet_builder.mutable_ftrace_events()->set_cpu(kCpuA);

  auto* compact_schd =
      packet_builder.mutable_ftrace_events()->mutable_compact_sched();

  // Implementation detail: The timestamp, target cpu, and pid matter. The other
  // values are copied to the output, but have no influence over the internal
  // logic.
  compact_schd->add_waking_comm_index(0);
  compact_schd->add_waking_common_flags(0);
  compact_schd->add_waking_prio(0);
  compact_schd->add_waking_timestamp(kHalfStep);
  compact_schd->add_waking_target_cpu(kCpuB);
  compact_schd->add_waking_pid(kPidB);

  compact_schd->add_waking_comm_index(0);
  compact_schd->add_waking_common_flags(0);
  compact_schd->add_waking_prio(0);
  compact_schd->add_waking_timestamp(kFullStep + kHalfStep);
  compact_schd->add_waking_target_cpu(kCpuB);
  compact_schd->add_waking_pid(kPidC);

  auto bytes = packet_builder.SerializeAsString();
  ASSERT_OK(transform_.Transform(context_, &bytes));

  protos::gen::TracePacket packet;
  packet.ParseFromString(bytes);

  ASSERT_TRUE(packet.has_ftrace_events());

  const auto& events = packet.ftrace_events();
  ASSERT_TRUE(events.has_compact_sched());

  ASSERT_EQ(events.compact_sched().waking_pid_size(), 1);
  ASSERT_EQ(events.compact_sched().waking_pid().at(0), kPidC);
}

// Timing information is based off delta-time values. When a row is removed
// from the compact sched arrays, downstream timing data is corrupted. The
// delta value of removed rows should be rolled into the next row.
TEST_F(FilterSchedWakingEventsTest, CorrectsTimeWhenRemovingWakingEvents) {
  // All the times are delta times. The commented times are the absolute times.
  std::array<uint64_t, 7> before = {
      0,
      kFullStep,  // 1
      kFullStep,  // 2
      kHalfStep,  // 2.5
      kHalfStep,  // 3
      kFullStep,  // 4
      kFullStep,  // 5
  };

  // These are the times that should be drop
  std::array<uint64_t, 3> drop_times = {
      kFullStep,  // 6
      kFullStep,  // 7
      kHalfStep,  // 7.5
  };

  // When the times are dropped, the times removed from drop_times should be
  // rolling into the first time. So it should got from 1 unit to 3.5 units.
  std::array<uint64_t, 2> after = {
      kFullStep,  // 8
      kFullStep,  // 9
  };

  protos::gen::TracePacket packet_builder;
  packet_builder.mutable_ftrace_events()->set_cpu(kCpuA);

  auto* compact_schd =
      packet_builder.mutable_ftrace_events()->mutable_compact_sched();

  // Before and after, this events should not be affected.
  for (auto time : before) {
    compact_schd->add_waking_comm_index(0);
    compact_schd->add_waking_common_flags(0);
    compact_schd->add_waking_prio(0);
    compact_schd->add_waking_timestamp(time);
    compact_schd->add_waking_target_cpu(kCpuB);
    compact_schd->add_waking_pid(kPidA);
  }

  // Use pid B so that these times will be dropped.
  for (auto time : drop_times) {
    compact_schd->add_waking_comm_index(0);
    compact_schd->add_waking_common_flags(0);
    compact_schd->add_waking_prio(0);
    compact_schd->add_waking_timestamp(time);
    compact_schd->add_waking_target_cpu(kCpuB);
    compact_schd->add_waking_pid(kPidB);
  }

  // After redaction, these events should still exist, but the first event in
  // this series, the timestamp should be larger (before of the dropped events).
  for (auto time : after) {
    compact_schd->add_waking_comm_index(0);
    compact_schd->add_waking_common_flags(0);
    compact_schd->add_waking_prio(0);
    compact_schd->add_waking_timestamp(time);
    compact_schd->add_waking_target_cpu(kCpuB);
    compact_schd->add_waking_pid(kPidA);
  }

  auto bytes = packet_builder.SerializeAsString();

  transform_.emplace<KeepFixedWakee<kPidA>>();
  ASSERT_OK(transform_.Transform(context_, &bytes));

  protos::gen::TracePacket packet;
  ASSERT_TRUE(packet.ParseFromString(bytes));

  ASSERT_TRUE(packet.has_ftrace_events());
  const auto& events = packet.ftrace_events();

  ASSERT_TRUE(events.has_compact_sched());
  const auto& times = packet.ftrace_events().compact_sched().waking_timestamp();

  ASSERT_EQ(times.size(), 9u);  // i.e. before + after

  // Nothing in the before should have changed.
  for (size_t i = 0; i < before.size(); ++i) {
    ASSERT_EQ(times[i], before[i]);
  }

  // Sum of all dropped event time.
  ASSERT_EQ(drop_times.size(), 3u);
  auto lost_time = drop_times[0] + drop_times[1] + drop_times[2];

  // Only the first of the two "after" events should have changed.
  ASSERT_EQ(times[before.size()], after[0] + lost_time);
  ASSERT_EQ(times[before.size() + 1], after[1]);
}

// This is an implementation detail. When an event is removed, the gap is
// collapsed into the next event by tracking the error created by removing the
// event. If implemented incorrectly, flipping between keep and remove will
// break as the error will not be reset correctly.
TEST_F(FilterSchedWakingEventsTest, RemovingWakingEventsThrashing) {
  //   X  : Drop this event
  //  [ ] : This is an event
  //   =  : Number of time units
  //
  //           X          X          X
  //  [==][==][=][==][==][=][==][==][=]
  //
  // Events are going to follow a "keep, keep, drop" pattern. All keep events
  // will be full time units. All drop events will be half time units.
  //
  // It is key to notice that the series ends on a removed event. This creates a
  // special: remove an event without an event to accept the error.
  std::array<uint64_t, 9> before = {
      0,          // abs time 0
      kFullStep,  // abs time 1
      kHalfStep,  // abs time 1.5

      kFullStep,  // abs time 2.5
      kFullStep,  // abs time 3.5
      kHalfStep,  // abs time 4

      kFullStep,  // abs time 5
      kFullStep,  // abs time 6
      kHalfStep,  // abs time 6.5
  };

  std::array<uint64_t, 6> after = {
      0,                      // abs time 0
      kFullStep,              // abs time 1
      kFullStep + kHalfStep,  // abs time 2.5
      kFullStep,              // abs time 3.5
      kFullStep + kHalfStep,  // abs time 5
      kFullStep,              // abs time 6
  };

  protos::gen::TracePacket packet_builder;
  packet_builder.mutable_ftrace_events()->set_cpu(kCpuA);

  auto* compact_schd =
      packet_builder.mutable_ftrace_events()->mutable_compact_sched();

  for (size_t i = 0; i < before.size(); ++i) {
    auto time = before[i];

    compact_schd->add_waking_comm_index(0);
    compact_schd->add_waking_common_flags(0);
    compact_schd->add_waking_prio(0);
    compact_schd->add_waking_timestamp(time);
    compact_schd->add_waking_target_cpu(kCpuB);

    // The pattern is "keep, keep, drop", so every third time should be assign
    // to pid B (only pid A is retained).
    if (i % 3 == 2) {
      compact_schd->add_waking_pid(kPidB);
    } else {
      compact_schd->add_waking_pid(kPidA);
    }
  }

  auto bytes = packet_builder.SerializeAsString();

  transform_.emplace<KeepFixedWakee<kPidA>>();
  ASSERT_OK(transform_.Transform(context_, &bytes));

  protos::gen::TracePacket packet;
  ASSERT_TRUE(packet.ParseFromString(bytes));

  ASSERT_TRUE(packet.has_ftrace_events());
  const auto& events = packet.ftrace_events();

  ASSERT_TRUE(events.has_compact_sched());
  const auto& times = packet.ftrace_events().compact_sched().waking_timestamp();

  ASSERT_EQ(times.size(), after.size());

  for (size_t i = 0; i < after.size(); ++i) {
    ASSERT_EQ(times[i], after[i]);
  }
}

}  // namespace perfetto::trace_redaction
