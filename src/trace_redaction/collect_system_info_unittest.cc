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

#include "src/trace_redaction/collect_system_info.h"
#include "src/base/test/status_matchers.h"
#include "src/trace_processor/util/status_macros.h"
#include "test/gtest_and_gmock.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/sched.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {

class CollectSystemInfoTest : public testing::Test {
 protected:
  base::Status Collect() {
    auto buffer = packet_.SerializeAsString();
    protos::pbzero::TracePacket::Decoder decoder(buffer);

    RETURN_IF_ERROR(collect_.Begin(&context_));
    RETURN_IF_ERROR(collect_.Collect(decoder, &context_));
    return collect_.End(&context_);
  }

  void InitializeEvent(uint32_t event_cpu, uint32_t pid) {
    auto* events = packet_.mutable_ftrace_events();
    events->set_cpu(event_cpu);

    auto* event = events->add_event();
    event->set_pid(pid);
  }

  void AppendSchedSwitch(int32_t next_pid) {
    auto& event = packet_.mutable_ftrace_events()->mutable_event()->back();

    auto* sched_switch = event.mutable_sched_switch();
    sched_switch->set_prev_pid(static_cast<int32_t>(event.pid()));
    sched_switch->set_next_pid(next_pid);
  }

  void AppendSchedWaking(int32_t sched_waking_pid) {
    auto event_cpu = packet_.ftrace_events().cpu();

    auto& event = packet_.mutable_ftrace_events()->mutable_event()->back();

    auto* sched_waking = event.mutable_sched_waking();
    sched_waking->set_pid(sched_waking_pid);
    sched_waking->set_target_cpu(static_cast<int32_t>(event_cpu));
  }

  protos::gen::TracePacket packet_;
  Context context_;
  CollectSystemInfo collect_;
};

TEST_F(CollectSystemInfoTest, UpdatesReservedPidUsingFtraceEvent) {
  InitializeEvent(7, 52);

  ASSERT_OK(Collect());
  ASSERT_EQ(context_.system_info->last_reserved_tid(), 52);
}

// Technically the cpu is added to ftrace_events and not ftrace_event, but to
// simplify the overall pattern, use InitializeEvent instead of creating an
// additional function.
TEST_F(CollectSystemInfoTest, UpdatesCpuCountUsingFtraceEvent) {
  InitializeEvent(7, 52);

  ASSERT_OK(Collect());
  ASSERT_EQ(context_.system_info->cpu_count(), 7u);
}

TEST_F(CollectSystemInfoTest, UpdatesReservedPidUsingSchedSwitchPrevPid) {
  InitializeEvent(7, 52);

  // Adds a switch event. Previous pid matches the event's pid (52).
  AppendSchedSwitch(8);

  ASSERT_OK(Collect());
  ASSERT_EQ(context_.system_info->last_reserved_tid(), 52);
}

TEST_F(CollectSystemInfoTest, UpdatesReservedPidUsingSchedSwitchNextPid) {
  InitializeEvent(7, 8);

  // Adds a switch event. Previous pid matches the event's pid (8).
  AppendSchedSwitch(52);

  ASSERT_OK(Collect());
  ASSERT_EQ(context_.system_info->last_reserved_tid(), 52);
}

TEST_F(CollectSystemInfoTest, UpdatesReservedPidUsingSchedWaking) {
  InitializeEvent(7, 8);
  AppendSchedWaking(9);  // pid 8 is waking pid 9

  ASSERT_OK(Collect());
  ASSERT_EQ(context_.system_info->last_reserved_tid(), 9);
}

TEST_F(CollectSystemInfoTest, UpdatesCpuCountUsingSchedWaking) {
  // Sched waking will contain the same cpu value as the event. When following
  // proper structure, there's no way to know which value (ftrace_events.cpu or
  // sched_waking.target_cpu).
  InitializeEvent(7, 8);
  AppendSchedWaking(9);

  ASSERT_OK(Collect());
  ASSERT_EQ(context_.system_info->cpu_count(), 7u);
}

}  // namespace perfetto::trace_redaction
