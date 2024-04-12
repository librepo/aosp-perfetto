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

#include "src/trace_redaction/redact_sched_switch.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/base/test/status_matchers.h"
#include "src/trace_redaction/build_timeline.h"
#include "test/gtest_and_gmock.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/sched.gen.h"

namespace perfetto::trace_redaction {

namespace {
constexpr uint64_t kUidA = 1;
constexpr uint64_t kUidB = 2;
constexpr uint64_t kUidC = 3;

constexpr int32_t kNoParent = 10;
constexpr int32_t kPidA = 11;
constexpr int32_t kPidB = 12;

constexpr std::string_view kCommA = "comm-a";
constexpr std::string_view kCommB = "comm-b";

}  // namespace

// Tests which nested messages and fields are removed.
class RedactSchedSwitchTest : public testing::Test {
 protected:
  base::Status Transform(protos::pbzero::FtraceEvent* event_message) {
    protos::gen::FtraceEvent event;
    event.set_timestamp(123456789);
    event.set_pid(kPidA);

    auto* sched_switch = event.mutable_sched_switch();
    sched_switch->set_prev_pid(kPidA);
    sched_switch->set_prev_comm(std::string(kCommA));
    sched_switch->set_next_pid(kPidB);
    sched_switch->set_next_comm(std::string(kCommB));

    auto event_str = event.SerializeAsString();
    protos::pbzero::FtraceEvent::Decoder event_decoder(event_str);

    RedactSchedSwitch transform;
    return transform.Redact(context_, event_decoder,
                            event_decoder.sched_switch(), event_message);
  }

  base::Status TimelineBefore() {
    BuildTimeline build;
    return build.Before(&context_);
  }

  base::Status TimelineAfter() {
    BuildTimeline build;
    return build.End(&context_);
  }

  Context* context() { return &context_; }

 private:
  Context context_;
};

TEST_F(RedactSchedSwitchTest, RejectMissingPackageUid) {
  // Add the timeline so the only failure would be the package uid.
  auto before = TimelineBefore();
  ASSERT_OK(before) << before.c_message();

  auto after = TimelineAfter();
  ASSERT_OK(after) << after.c_message();

  protos::gen::FtraceEvent event;
  protozero::HeapBuffered<protos::pbzero::FtraceEvent> event_message;

  auto result = Transform(event_message.get());
  ASSERT_FALSE(result.ok()) << result.c_message();
}

TEST_F(RedactSchedSwitchTest, RejectMissingTimeline) {
  context()->package_uid = kUidA;

  protos::gen::FtraceEvent event;
  protozero::HeapBuffered<protos::pbzero::FtraceEvent> event_message;

  auto result = Transform(event_message.get());
  ASSERT_FALSE(result.ok()) << result.c_message();
}

TEST_F(RedactSchedSwitchTest, ClearsPrevAndNext) {
  auto before = TimelineBefore();
  ASSERT_OK(before) << before.c_message();

  context()->timeline->Append(
      ProcessThreadTimeline::Event::Open(0, kPidA, kNoParent, kUidA));
  context()->timeline->Append(
      ProcessThreadTimeline::Event::Open(0, kPidB, kNoParent, kUidB));

  auto after = TimelineAfter();
  ASSERT_OK(after) << after.c_message();

  // No pids connect to this uid.
  context()->package_uid = kUidC;

  protozero::HeapBuffered<protos::pbzero::FtraceEvent> event_message;
  auto result = Transform(event_message.get());
  ASSERT_OK(result) << result.c_message();

  protos::gen::FtraceEvent event;
  event.ParseFromString(event_message.SerializeAsString());

  ASSERT_TRUE(event.has_sched_switch());
  ASSERT_FALSE(event.sched_switch().has_prev_comm());
  ASSERT_FALSE(event.sched_switch().has_next_comm());
}

TEST_F(RedactSchedSwitchTest, ClearsPrev) {
  auto before = TimelineBefore();
  ASSERT_OK(before) << before.c_message();

  context()->timeline->Append(
      ProcessThreadTimeline::Event::Open(0, kPidA, kNoParent, kUidA));
  context()->timeline->Append(
      ProcessThreadTimeline::Event::Open(0, kPidB, kNoParent, kUidB));

  auto after = TimelineAfter();
  ASSERT_OK(after) << after.c_message();

  context()->package_uid = kUidB;

  protozero::HeapBuffered<protos::pbzero::FtraceEvent> event_message;
  auto result = Transform(event_message.get());
  ASSERT_OK(result) << result.c_message();

  protos::gen::FtraceEvent event;
  event.ParseFromString(event_message.SerializeAsString());

  ASSERT_TRUE(event.has_sched_switch());
  ASSERT_FALSE(event.sched_switch().has_prev_comm());
  ASSERT_TRUE(event.sched_switch().has_next_comm());
}

TEST_F(RedactSchedSwitchTest, ClearNext) {
  auto before = TimelineBefore();
  ASSERT_OK(before) << before.c_message();

  context()->timeline->Append(
      ProcessThreadTimeline::Event::Open(0, kPidA, kNoParent, kUidA));
  context()->timeline->Append(
      ProcessThreadTimeline::Event::Open(0, kPidB, kNoParent, kUidB));

  auto after = TimelineAfter();
  ASSERT_OK(after) << after.c_message();

  context()->package_uid = kUidA;

  protozero::HeapBuffered<protos::pbzero::FtraceEvent> event_message;
  auto result = Transform(event_message.get());
  ASSERT_OK(result) << result.c_message();

  protos::gen::FtraceEvent event;
  event.ParseFromString(event_message.SerializeAsString());

  ASSERT_TRUE(event.has_sched_switch());
  ASSERT_TRUE(event.sched_switch().has_prev_comm());
  ASSERT_FALSE(event.sched_switch().has_next_comm());
}

}  // namespace perfetto::trace_redaction
