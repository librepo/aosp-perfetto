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
#include "test/gtest_and_gmock.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/task.gen.h"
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

constexpr auto kCommA = "comm-a";
}  // namespace

// Tests which nested messages and fields are removed.
class RedactTaskNewTaskTest : public testing::Test {
 protected:
  void SetUp() override {
    // Create a packet where two pids are swapping back-and-forth.
    auto* bundle = packet_.mutable_ftrace_events();
    bundle->set_cpu(kCpuA);

    auto* event = bundle->add_event();

    event->set_timestamp(kTimeA);
    event->set_pid(kPidParent);

    auto* new_task = event->mutable_task_newtask();
    new_task->set_clone_flags(0);
    new_task->set_comm(kCommA);
    new_task->set_oom_score_adj(0);
    new_task->set_pid(kPidA);

    // PID A and PID B need to be attached to different packages (UID) so that
    // its possible to include one but not the other.
    context_.timeline = std::make_unique<ProcessThreadTimeline>();
    context_.timeline->Append(
        ProcessThreadTimeline::Event::Open(kTimeA, kPidA, kPidParent, kUidA));
    context_.timeline->Sort();
  }

  protos::gen::TracePacket packet_;
  Context context_;
};

// Because the event belongs to the target package (uid A), the comm should not
// change (becaused ClearComms is used).
TEST_F(RedactTaskNewTaskTest, KeepsComm) {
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

  ASSERT_TRUE(event.has_task_newtask());

  const auto& new_task = event.task_newtask();

  ASSERT_TRUE(new_task.has_comm());
  ASSERT_EQ(new_task.comm(), kCommA);
}

// Because the event does not belong to the target package (uid B), the comm
// should be cleared (becaused ClearComms is used).
TEST_F(RedactTaskNewTaskTest, RemovesComm) {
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

  ASSERT_TRUE(event.has_task_newtask());

  const auto& new_task = event.task_newtask();

  ASSERT_TRUE(new_task.has_comm());
  ASSERT_TRUE(new_task.comm().empty());
}

}  // namespace perfetto::trace_redaction
