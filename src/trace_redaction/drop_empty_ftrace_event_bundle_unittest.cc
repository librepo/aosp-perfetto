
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

#include "src/trace_redaction/drop_empty_ftrace_event_bundle.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ftrace/ftrace.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"
#include "test/gtest_and_gmock.h"

// After other transformations are done running, empty ftrace event bundles may
// be left behind.
//
// A ftrace packet is considered empty when there is no:
//
//  - kEventFieldNumber
//  - kCompactSchedFieldNumber

namespace perfetto::trace_redaction {

// Retains ftrace events
TEST(DropEmptyFtraceEventBundleMembers, DoesNotDropFtraceEvents) {
  auto beforePacket = protos::gen::TracePacket();

  auto* ftrace_events = beforePacket.mutable_ftrace_events();
  ftrace_events->set_cpu(0);
  ftrace_events->add_event();

  ASSERT_EQ(ftrace_events->event_size(), 1);

  Context context;
  auto inputBuffer = beforePacket.SerializeAsString();

  DropEmptyFtraceEventBundle transform;
  ASSERT_TRUE(transform.Transform(context, &inputBuffer).ok());

  auto afterPacket = protos::gen::TracePacket();
  afterPacket.ParseFromString(inputBuffer);

  ASSERT_TRUE(afterPacket.has_ftrace_events());
  ASSERT_EQ(afterPacket.ftrace_events().event_size(), 1);
}

TEST(DropEmptyFtraceEventBundleMembers, DoesNotDropCompactSched) {
  auto beforePacket = protos::gen::TracePacket();

  auto* ftrace_events = beforePacket.mutable_ftrace_events();
  ftrace_events->set_cpu(0);
  ftrace_events->mutable_compact_sched();

  ASSERT_TRUE(ftrace_events->has_compact_sched());

  Context context;
  auto inputBuffer = beforePacket.SerializeAsString();

  DropEmptyFtraceEventBundle transform;
  ASSERT_TRUE(transform.Transform(context, &inputBuffer).ok());

  auto afterPacket = protos::gen::TracePacket();
  afterPacket.ParseFromString(inputBuffer);

  ASSERT_TRUE(afterPacket.has_ftrace_events());
  ASSERT_TRUE(afterPacket.ftrace_events().has_compact_sched());
}

TEST(DropEmptyFtraceEventBundleMembers, DropsWithoutEventsOrCompactSched) {
  auto beforePacket = protos::gen::TracePacket();

  auto* ftrace_events = beforePacket.mutable_ftrace_events();
  ftrace_events->set_cpu(0);
  ftrace_events->set_lost_events(false);
  ftrace_events->set_ftrace_clock(
      protos::gen::FtraceClock::FTRACE_CLOCK_GLOBAL);
  ftrace_events->set_ftrace_timestamp(1000000);
  ftrace_events->set_boot_timestamp(1000000);
  ftrace_events->add_error()->set_timestamp(200);
  ftrace_events->set_last_read_event_timestamp(1000000);
  ftrace_events->set_previous_bundle_end_timestamp(1000000);

  Context context;
  auto inputBuffer = beforePacket.SerializeAsString();

  DropEmptyFtraceEventBundle transform;
  ASSERT_TRUE(transform.Transform(context, &inputBuffer).ok());

  auto afterPacket = protos::gen::TracePacket();
  afterPacket.ParseFromString(inputBuffer);

  ASSERT_FALSE(afterPacket.has_ftrace_events());
}

}  // namespace perfetto::trace_redaction
