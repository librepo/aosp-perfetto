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

#include "src/trace_redaction/annotate_cpu_occupancy.h"
#include "src/base/test/status_matchers.h"
#include "src/trace_processor/util/status_macros.h"
#include "test/gtest_and_gmock.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/sched.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {
namespace {

constexpr uint64_t kHalfStep = 500;
constexpr uint64_t kFullStep = kHalfStep * 2;

constexpr uint64_t kTimeA = kFullStep;
constexpr uint64_t kTimeB = kFullStep * 2;

constexpr int32_t kParent = 0;
constexpr int32_t kPidA = 10;
constexpr int32_t kPidB = 11;

constexpr int32_t kCpuA = 70;
constexpr int32_t kCpuB = 71;

}  // namespace

class AnnotateCpuOccupancyTest : public testing::Test {
 protected:
  void SetUp() {
    collect_.Begin(&context_);

    // Open/Close events are necessary for queries to work. Configure Pid A and
    // Pid B to "just be running".
    context_.timeline->Append(
        ProcessThreadTimeline::Event::Open(kTimeA, kPidA, kParent));
    context_.timeline->Append(
        ProcessThreadTimeline::Event::Open(kTimeA, kPidB, kParent));
  }

  base::Status Collect() {
    auto packet_str = packet_.SerializeAsString();

    protos::pbzero::TracePacket::Decoder decoder(packet_str);

    RETURN_IF_ERROR(collect_.Collect(decoder, &context_));
    return collect_.End(&context_);
  }

  protos::gen::TracePacket packet_;

  Context context_;
  AnnotateCpuOccupancy collect_;

  // TIME     PID     CPU
  // -------+-------+-------
  // TIME A | PID A | CPU A
  //        | PID B | CPU A
  // TIME B | PID A | CPU B
  //        | PID B | CPU B
  std::vector<ProcessThreadTimeline::Occupancy> events_ = {
      {kTimeA, kPidA, kCpuA},
      {kTimeA, kPidB, kCpuA},
      {kTimeB, kPidA, kCpuB},
      {kTimeB, kPidB, kCpuB},
  };
};

// Creates a packet with four waking events. There are two events for Pid A and
// two events for Pid B. Each pid spends some time on each CPU.
TEST_F(AnnotateCpuOccupancyTest, PullsDataFromFtraceWaking) {
  auto* bundle = packet_.mutable_ftrace_events();

  for (const auto& occupy_event : events_) {
    auto* event = bundle->add_event();
    event->set_timestamp(occupy_event.ts);

    auto* waking = event->mutable_sched_waking();
    waking->set_pid(occupy_event.pid);
    waking->set_target_cpu(occupy_event.cpu);
  }

  ASSERT_OK(Collect());

  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeA, kPidA).cpu, kCpuA);
  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeA, kPidB).cpu, kCpuA);

  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeB, kPidA).cpu, kCpuB);
  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeB, kPidB).cpu, kCpuB);
}

TEST_F(AnnotateCpuOccupancyTest, PullsDataFromCompSched) {
  auto* bundle = packet_.mutable_ftrace_events();

  auto* ts = bundle->mutable_compact_sched()->mutable_waking_timestamp();
  auto* pid = bundle->mutable_compact_sched()->mutable_waking_pid();
  auto* cpu = bundle->mutable_compact_sched()->mutable_waking_target_cpu();

  for (const auto& occupy_event : events_) {
    ts->push_back(occupy_event.ts);
    pid->push_back(occupy_event.pid);
    cpu->push_back(occupy_event.cpu);
  }

  ASSERT_OK(Collect());

  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeA, kPidA).cpu, kCpuA);
  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeA, kPidB).cpu, kCpuA);

  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeB, kPidA).cpu, kCpuB);
  ASSERT_EQ(context_.timeline->FindOccupancy(kTimeB, kPidB).cpu, kCpuB);
}

// A valid trace will have the same number of time, pid, and cpu values. If
// they're the wrong length, then the trace is corrupt. Simulate that here.
TEST_F(AnnotateCpuOccupancyTest, ReturnsErrorInconsistentArrayLengths) {
  auto* bundle = packet_.mutable_ftrace_events();

  auto* ts = bundle->mutable_compact_sched()->mutable_waking_timestamp();
  auto* pid = bundle->mutable_compact_sched()->mutable_waking_pid();
  auto* cpu = bundle->mutable_compact_sched()->mutable_waking_target_cpu();

  for (const auto& occupy_event : events_) {
    ts->push_back(occupy_event.ts);
    pid->push_back(occupy_event.pid);
    cpu->push_back(occupy_event.cpu);
  }

  cpu->pop_back();

  ASSERT_FALSE(Collect().ok());
}

}  // namespace perfetto::trace_redaction
