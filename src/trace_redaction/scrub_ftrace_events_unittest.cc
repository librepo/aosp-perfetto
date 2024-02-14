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

#include "scrub_ftrace_events.h"

#include <protos/perfetto/trace/ftrace/ftrace_event.gen.h>
#include <protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h>
#include <protos/perfetto/trace/ftrace/power.gen.h>
#include <protos/perfetto/trace/ftrace/task.gen.h>
#include <src/base/test/status_matchers.h>

#include "protos/perfetto/trace/trace_packet.gen.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

namespace {
// task_rename should be in the allow-list.
void AddTaskRename(protos::gen::FtraceEventBundle* bundle,
                   int32_t pid,
                   const std::string& old_comm,
                   const std::string& new_comm) {
  auto* e = bundle->add_event();
  e->mutable_task_rename()->set_pid(pid);
  e->mutable_task_rename()->set_oldcomm(old_comm);
  e->mutable_task_rename()->set_oldcomm(new_comm);
}

void AddClockSetRate(protos::gen::FtraceEventBundle* bundle,
                     uint64_t cpu,
                     const std::string& name,
                     uint64_t state) {
  auto* e = bundle->add_event();
  e->mutable_clock_set_rate()->set_cpu_id(cpu);
  e->mutable_clock_set_rate()->set_name(name);
  e->mutable_clock_set_rate()->set_state(state);
}
}  // namespace

TEST(ScrubFtraceEventsTest, KeepsAllowedEvents) {
  protos::gen::TracePacket trace_packet;
  auto* ftrace_events = trace_packet.mutable_ftrace_events();

  AddTaskRename(ftrace_events, 7, "old_comm", "new_comm_7");
  AddTaskRename(ftrace_events, 8, "old_comm", "new_comm_8");
  AddTaskRename(ftrace_events, 9, "old_comm", "new_comm_9");

  auto original_packet = trace_packet.SerializeAsString();
  auto packet = original_packet;

  Context not_used;

  ScrubFtraceEvents transform;
  ASSERT_OK(transform.Transform(not_used, &packet));

  // The packet only had allow-listed events, so the packet shouldn't change.
  ASSERT_EQ(original_packet, packet);
}

// Only the specific non-allowed events should be removed from the event list.
TEST(ScrubFtraceEventsTest, OnlyDropsNotAllowedEvents) {
  // AddTaskRename >> Keep
  // AddClockSetRate >> Drop
  protos::gen::TracePacket original_packet;
  AddTaskRename(original_packet.mutable_ftrace_events(), 7, "old_comm",
                "new_comm_7");
  AddClockSetRate(original_packet.mutable_ftrace_events(), 0, "cool cpu name",
                  1);
  AddTaskRename(original_packet.mutable_ftrace_events(), 8, "old_comm",
                "new_comm_8");
  AddTaskRename(original_packet.mutable_ftrace_events(), 9, "old_comm",
                "new_comm_9");
  auto packet = original_packet.SerializeAsString();

  Context not_used;

  ScrubFtraceEvents transform;
  ASSERT_OK(transform.Transform(not_used, &packet));

  protos::gen::TracePacket modified_packet;
  ASSERT_TRUE(modified_packet.ParseFromString(packet));

  // Only the clock set rate event should have been removed (drop 1 of the 4
  // events).
  ASSERT_TRUE(modified_packet.has_ftrace_events());
  ASSERT_EQ(modified_packet.ftrace_events().event_size(), 3);

  // All ftrace events should be rename events.
  const auto& events = modified_packet.ftrace_events().event();

  ASSERT_TRUE(events.at(0).has_task_rename());
  ASSERT_EQ(events.at(0).task_rename().pid(), 7);

  ASSERT_TRUE(events.at(1).has_task_rename());
  ASSERT_EQ(events.at(1).task_rename().pid(), 8);

  ASSERT_TRUE(events.at(2).has_task_rename());
  ASSERT_EQ(events.at(2).task_rename().pid(), 9);
}

}  // namespace perfetto::trace_redaction
