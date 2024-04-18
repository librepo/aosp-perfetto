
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

#include "src/trace_redaction/collect_frame_cookies.h"
#include "src/base/test/status_matchers.h"
#include "src/trace_redaction/collect_timeline_events.h"
#include "test/gtest_and_gmock.h"

#include "protos/perfetto/trace/android/frame_timeline_event.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

constexpr uint64_t kTimestampA = 0;
constexpr uint64_t kTimestampB = 1000;
constexpr uint64_t kTimestampC = 2000;
constexpr uint64_t kTimestampD = 3000;
constexpr uint64_t kTimestampE = 3000;

constexpr int64_t kCookieA = 1234;
constexpr int64_t kCookieB = 2345;

// Start at 1, amd not zero, because zero hnas special meaning (system uid).
constexpr uint64_t kUidIncluded = 1;
constexpr uint64_t kUidExcluded = 2;

constexpr int32_t kPidNone = 10;
constexpr int32_t kPidA = 11;
constexpr int32_t kPidB = 12;

}  // namespace

class FrameCookieFixture {
 protected:
  std::string CreateExpectedSurfaceFrameStart(uint64_t ts,
                                              int32_t pid,
                                              int64_t cookie) const {
    protos::gen::TracePacket packet;
    packet.set_timestamp(ts);

    auto* start = packet.mutable_frame_timeline_event()
                      ->mutable_expected_surface_frame_start();
    start->set_cookie(cookie);
    start->set_pid(pid);

    return packet.SerializeAsString();
  }

  std::string CreateActualSurfaceFrameStart(uint64_t ts,
                                            int32_t pid,
                                            int64_t cookie) const {
    protos::gen::TracePacket packet;
    packet.set_timestamp(ts);

    auto* start = packet.mutable_frame_timeline_event()
                      ->mutable_actual_surface_frame_start();
    start->set_cookie(cookie);
    start->set_pid(pid);

    return packet.SerializeAsString();
  }

  std::string CreateExpectedDisplayFrameStart(uint64_t ts,
                                              int32_t pid,
                                              int64_t cookie) const {
    protos::gen::TracePacket packet;
    packet.set_timestamp(ts);

    auto* start = packet.mutable_frame_timeline_event()
                      ->mutable_expected_display_frame_start();
    start->set_cookie(cookie);
    start->set_pid(pid);

    return packet.SerializeAsString();
  }

  std::string CreateActualDisplayFrameStart(uint64_t ts,
                                            int32_t pid,
                                            int64_t cookie) const {
    protos::gen::TracePacket packet;
    packet.set_timestamp(ts);

    auto* start = packet.mutable_frame_timeline_event()
                      ->mutable_actual_display_frame_start();
    start->set_cookie(cookie);
    start->set_pid(pid);

    return packet.SerializeAsString();
  }

  std::string CreateFrameEnd(uint64_t ts, int64_t cookie) const {
    protos::gen::TracePacket packet;
    packet.set_timestamp(ts);

    auto* start = packet.mutable_frame_timeline_event()->mutable_frame_end();
    start->set_cookie(cookie);

    return packet.SerializeAsString();
  }

  void CollectEvents(std::initializer_list<ProcessThreadTimeline::Event> events,
                     Context* context) const {
    CollectTimelineEvents collect;
    ASSERT_OK(collect.Begin(context));

    for (const auto& event : events) {
      context->timeline->Append(event);
    }

    ASSERT_OK(collect.End(context));
  }

  void CollectCookies(std::initializer_list<std::string> packets,
                      Context* context) const {
    CollectFrameCookies collect;
    ASSERT_OK(collect.Begin(context));

    for (const auto& packet : packets) {
      protos::pbzero::TracePacket::Decoder decoder(packet);
      ASSERT_OK(collect.Collect(decoder, context));
    }

    ASSERT_OK(collect.End(context));
  }
};

class CollectFrameCookiesTest : public testing::Test,
                                protected FrameCookieFixture {
 protected:
  Context context_;
};

TEST_F(CollectFrameCookiesTest, ExtractsExpectedSurfaceFrameStart) {
  CollectCookies(
      {CreateExpectedSurfaceFrameStart(kTimestampA, kPidA, kCookieA)},
      &context_);

  ASSERT_EQ(context_.global_frame_cookies.size(), 1u);

  auto& cookie = context_.global_frame_cookies.back();
  ASSERT_EQ(cookie.cookie, kCookieA);
  ASSERT_EQ(cookie.pid, kPidA);
  ASSERT_EQ(cookie.ts, kTimestampA);
}

TEST_F(CollectFrameCookiesTest, ExtractsActualSurfaceFrameStart) {
  CollectCookies({CreateActualSurfaceFrameStart(kTimestampA, kPidA, kCookieA)},
                 &context_);

  ASSERT_EQ(context_.global_frame_cookies.size(), 1u);

  auto& cookie = context_.global_frame_cookies.back();
  ASSERT_EQ(cookie.cookie, kCookieA);
  ASSERT_EQ(cookie.pid, kPidA);
  ASSERT_EQ(cookie.ts, kTimestampA);
}

TEST_F(CollectFrameCookiesTest, ExtractsExpectedDisplayFrameStart) {
  CollectCookies(
      {CreateExpectedDisplayFrameStart(kTimestampA, kPidA, kCookieA)},
      &context_);

  ASSERT_EQ(context_.global_frame_cookies.size(), 1u);

  auto& cookie = context_.global_frame_cookies.back();
  ASSERT_EQ(cookie.cookie, kCookieA);
  ASSERT_EQ(cookie.pid, kPidA);
  ASSERT_EQ(cookie.ts, kTimestampA);
}

TEST_F(CollectFrameCookiesTest, ExtractsActualDisplayFrameStart) {
  CollectCookies({CreateActualDisplayFrameStart(kTimestampA, kPidA, kCookieA)},
                 &context_);

  ASSERT_EQ(context_.global_frame_cookies.size(), 1u);

  auto& cookie = context_.global_frame_cookies.back();
  ASSERT_EQ(cookie.cookie, kCookieA);
  ASSERT_EQ(cookie.pid, kPidA);
  ASSERT_EQ(cookie.ts, kTimestampA);
}

// End events have no influence during the collect phase because they don't have
// a direct connection to a process. They're indirectly connected to a pid via a
// start event (via a common cookie value).
TEST_F(CollectFrameCookiesTest, IgnoresFrameEnd) {
  CollectCookies({CreateFrameEnd(kTimestampA, kPidA)}, &context_);

  ASSERT_TRUE(context_.global_frame_cookies.empty());
}

class BuildFrameCookiesTest : public testing::Test,
                              protected FrameCookieFixture {
 protected:
  void SetUp() {
    // Use CollectTimelineEvents to populate the timeline correctly
    // (specifically Begin() and End()).
    //
    //  Package (A)
    //  |
    //  +-- Process (A)
    //      |
    //      +-- Thread (B)
    CollectEvents(
        {
            ProcessThreadTimeline::Event::Open(kTimestampA, kPidA, kPidNone,
                                               kUidIncluded),
            ProcessThreadTimeline::Event::Open(kTimestampA, kPidB, kPidA),
        },
        &context_);

    CollectCookies(
        {
            CreateActualSurfaceFrameStart(kTimestampA, kPidA, kCookieA),
            CreateActualSurfaceFrameStart(kTimestampA, kPidB, kCookieB),
        },
        &context_);
  }

  Context context_;
};

TEST_F(BuildFrameCookiesTest, IncludesCookiesConnectedToPackage) {
  context_.package_uid = kUidIncluded;

  // Everything is connected to kUidInclude, so everything should be moved from
  // the global set to the package set.
  ReduceFrameCookies reduce;
  reduce.Build(&context_);

  ASSERT_EQ(context_.package_frame_cookies.size(), 2u);
  ASSERT_TRUE(context_.package_frame_cookies.count(kCookieA));
  ASSERT_TRUE(context_.package_frame_cookies.count(kCookieB));
}

TEST_F(BuildFrameCookiesTest, ExcludesCookiesDisconnectedFromPackage) {
  context_.package_uid = kUidExcluded;

  // Nothing is connected to kUidExcluded, so nothing should be moved from the
  // global set to the package set.
  ReduceFrameCookies reduce;
  reduce.Build(&context_);

  ASSERT_TRUE(context_.package_frame_cookies.empty());
}

class FilterFrameEventsTest : public testing::Test,
                              protected FrameCookieFixture {
 protected:
  void SetUp() {
    // This test needs to assume that all pids are connected to the target
    // package.
    context_.package_uid = kUidIncluded;

    // Time A   +- Time B       +- Time C    +- Time D   +- Time E
    //          |                            |
    //          +------------ Pid A ---------+
    //
    // The pid will be active from time b to time d. Time A will be used for
    // "before active". Time C will be used for "while active". Time E will be
    // used for "after active".
    CollectEvents(
        {
            ProcessThreadTimeline::Event::Open(kTimestampB, kPidA, kPidNone,
                                               kUidIncluded),
            ProcessThreadTimeline::Event::Close(kTimestampD, kPidA),
        },
        &context_);
  }

  ReduceFrameCookies reduce_;
  FilterFrameEvents filter_;
  Context context_;
};

TEST_F(FilterFrameEventsTest, RejectDisplayFrameStartBeforePidIsActive) {
  // Time A is before pid is active.
  auto packet = CreateActualDisplayFrameStart(kTimestampA, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RejectActualSurfaceFrameStartBeforePidIsActive) {
  // Time A is before pid is active.
  auto packet = CreateActualSurfaceFrameStart(kTimestampA, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest,
       RejectExpectedDisplayFrameStartBeforePidIsActive) {
  // Time A is before pid is active.
  auto packet = CreateExpectedDisplayFrameStart(kTimestampA, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest,
       RejectExpectedSurfaceFrameStartBeforePidIsActive) {
  // Time A is before pid is active.
  auto packet = CreateExpectedSurfaceFrameStart(kTimestampA, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RetainActualDisplayFrameStartWhenPidIsActive) {
  // Time C is between the pid's start and end times.
  auto packet = CreateActualDisplayFrameStart(kTimestampC, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_TRUE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RetainActualSurfaceFrameStartWhenPidIsActive) {
  // Time C is between the pid's start and end times.
  auto packet = CreateActualSurfaceFrameStart(kTimestampC, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_TRUE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RetainExpectedDisplayFrameStartWhenPidIsActive) {
  // Time C is between the pid's start and end times.
  auto packet = CreateExpectedDisplayFrameStart(kTimestampC, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_TRUE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RetainExpectedSurfaceFrameStartWhenPidIsActive) {
  // Time C is between the pid's start and end times.
  auto packet = CreateExpectedSurfaceFrameStart(kTimestampC, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_TRUE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RejectDisplayFrameStartAfterPidIsActive) {
  // Time E is after pid is active.
  auto packet = CreateActualDisplayFrameStart(kTimestampE, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RejectActualSurfaceFrameAfterPidIsActive) {
  // Time E is after pid is active.
  auto packet = CreateActualSurfaceFrameStart(kTimestampE, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RejectExpectedDisplayFrameAfterPidIsActive) {
  // Time E is after pid is active.
  auto packet = CreateExpectedDisplayFrameStart(kTimestampE, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

TEST_F(FilterFrameEventsTest, RejectExpectedSurfaceFrameAfterPidIsActive) {
  // Time E is after pid is active.
  auto packet = CreateExpectedSurfaceFrameStart(kTimestampE, kPidA, kCookieA);

  CollectCookies({packet}, &context_);
  ASSERT_OK(reduce_.Build(&context_));

  ASSERT_FALSE(filter_.KeepPacket(context_, packet));
}

}  // namespace perfetto::trace_redaction
