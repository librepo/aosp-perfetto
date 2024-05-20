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

#include "src/base/test/status_matchers.h"
#include "src/trace_redaction/redact_sched_switch.h"
#include "src/trace_redaction/trace_redaction_framework.h"
#include "test/gtest_and_gmock.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/sched.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {

namespace {
constexpr uint64_t kUidA = 1;
constexpr uint64_t kUidB = 2;

constexpr int32_t kPidParent = 10;
constexpr int32_t kPidA = 11;

constexpr int32_t kCpuA = 0;

constexpr uint64_t kTimeA = 0;
constexpr uint64_t kTimeB = 1000;

constexpr auto kCommA = "comm-a";
}  // namespace

class RedactProcessFreeTest : public testing::Test {
 protected:
  void SetUp() override {
    auto* bundle = packet_.mutable_ftrace_events();
    bundle->set_cpu(kCpuA);

    auto* event = bundle->add_event();
    event->set_timestamp(kTimeB);
    event->set_pid(kPidParent);

    auto* process_free = event->mutable_sched_process_free();
    process_free->set_comm(kCommA);
    process_free->set_pid(kPidA);
    process_free->set_prio(0);

    context_.timeline = std::make_unique<ProcessThreadTimeline>();
    context_.timeline->Append(
        ProcessThreadTimeline::Event::Open(kTimeA, kPidA, kPidParent, kUidA));

    // This must be the same time as the free event. The free event would have
    // been written to the timeline.
    context_.timeline->Append(
        ProcessThreadTimeline::Event::Close(kTimeB, kPidA));
    context_.timeline->Sort();
  }

  protos::gen::TracePacket packet_;
  Context context_;
};

// ClearComms will clear the comm value if a pid is connected to the target
// package. Because free events are close events and close events are
// non-inclusive, the comm value should be cleared, event if the process was
// previously connected to the package.
TEST_F(RedactProcessFreeTest, ClearsCommWhenConnected) {
  RedactSchedSwitchHarness harness;
  harness.emplace_transform<ClearComms>();

  context_.package_uid = kUidA;

  auto buffer = packet_.SerializeAsString();
  ASSERT_OK(harness.Transform(context_, &buffer));

  protos::gen::TracePacket redacted_packet;
  redacted_packet.ParseFromString(buffer);

  ASSERT_TRUE(redacted_packet.has_ftrace_events());
  ASSERT_EQ(redacted_packet.ftrace_events().event_size(), 1);

  const auto& event = redacted_packet.ftrace_events().event().at(0);

  ASSERT_TRUE(event.has_sched_process_free());

  const auto& process_free = event.sched_process_free();

  ASSERT_TRUE(process_free.has_comm());
  ASSERT_TRUE(process_free.comm().empty());
}

TEST_F(RedactProcessFreeTest, ClearsCommWhenNotConnected) {
  RedactSchedSwitchHarness harness;
  harness.emplace_transform<ClearComms>();

  context_.package_uid = kUidB;

  auto buffer = packet_.SerializeAsString();
  ASSERT_OK(harness.Transform(context_, &buffer));

  protos::gen::TracePacket redacted_packet;
  redacted_packet.ParseFromString(buffer);

  ASSERT_TRUE(redacted_packet.has_ftrace_events());
  ASSERT_EQ(redacted_packet.ftrace_events().event_size(), 1);

  const auto& event = redacted_packet.ftrace_events().event().at(0);

  ASSERT_TRUE(event.has_sched_process_free());

  const auto& process_free = event.sched_process_free();

  ASSERT_TRUE(process_free.has_comm());
  ASSERT_TRUE(process_free.comm().empty());
}

}  // namespace perfetto::trace_redaction
