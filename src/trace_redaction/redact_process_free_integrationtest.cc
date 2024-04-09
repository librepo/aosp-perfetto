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

#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "src/base/test/status_matchers.h"
#include "src/trace_redaction/build_timeline.h"
#include "src/trace_redaction/optimize_timeline.h"
#include "src/trace_redaction/redact_process_free.h"
#include "src/trace_redaction/trace_redaction_integration_fixture.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

// packet {
//   process_tree {
//     processes {
//       pid: 7207
//       ppid: 1092
//       uid: 10132
//     }
//
//     threads {
//       tid: 7868
//       tgid: 7207
//     }
//   }
// }
//
// packet {
//   ftrace_events {
//     event {
//       timestamp: 6702094417216568
//       pid: 50
//       sched_process_free {
//         comm: "AsyncTask #201"
//         pid: 7868
//         prio: 120
//       }
//     }
//   }
// }
class RedactProcessFreeUnittest : public testing::Test,
                                  protected TraceRedactionIntegrationFixure {
 protected:
  void SetUp() {
    trace_redactor()->emplace_collect<BuildTimeline>();
    trace_redactor()->emplace_build<OptimizeTimeline>();

    auto* redact_ftrace_event =
        trace_redactor()->emplace_transform<RedactFtraceEvent>();
    redact_ftrace_event->emplace_back<RedactProcessFree>();
  }
};

// This test does not test any logic, but instead ensure the test data contains
// the expected data used in the later tests.
TEST_F(RedactProcessFreeUnittest, ContainsTheCorrectEvents) {
  auto original = LoadOriginal();
  ASSERT_OK(original) << original.status().c_message();

  auto events = FindFtraceEvents(
      *original, protos::pbzero::FtraceEvent::kSchedProcessFreeFieldNumber);

  // Convert the events to a ordered collection of pids, making it easier to
  // compate them.
  std::vector<int32_t> pids;
  for (auto event : events) {
    protos::pbzero::SchedProcessFreeFtraceEvent::Decoder decoder(
        event.as_bytes());
    pids.push_back(decoder.pid());
  }
  std::sort(pids.begin(), pids.end());

  ASSERT_EQ(pids.size(), 5u);

  ASSERT_EQ(pids[0], 7868);
  ASSERT_EQ(pids[1], 7971);
  ASSERT_EQ(pids[2], 7972);
  ASSERT_EQ(pids[3], 7973);
  ASSERT_EQ(pids[4], 7974);
}

// No events belong to this package. Every comm should be removed.
TEST_F(RedactProcessFreeUnittest, RemovesCommForExcludedPid) {
  context()->package_uid = 10131;

  auto redact_result = Redact();
  ASSERT_OK(redact_result) << redact_result.c_message();

  auto redacted_trace = LoadRedacted();
  ASSERT_OK(redacted_trace) << redacted_trace.status().c_message();

  auto events = FindFtraceEvents(
      *redacted_trace,
      protos::pbzero::FtraceEvent::kSchedProcessFreeFieldNumber);

  ASSERT_EQ(events.size(), 5u);

  for (auto event : events) {
    protos::pbzero::SchedProcessFreeFtraceEvent::Decoder decoder(
        event.as_bytes());
    ASSERT_FALSE(decoder.has_comm());
  }
}

// Even if a pid belongs to a package, it should be removed.
//
// pid 7868 belongs to package 10132.
TEST_F(RedactProcessFreeUnittest, RemovesCommForIncludedPid) {
  context()->package_uid = 10132;

  auto redact_result = Redact();
  ASSERT_OK(redact_result) << redact_result.c_message();

  auto redacted_trace = LoadRedacted();
  ASSERT_OK(redacted_trace) << redacted_trace.status().c_message();

  auto events = FindFtraceEvents(
      *redacted_trace,
      protos::pbzero::FtraceEvent::kSchedProcessFreeFieldNumber);

  ASSERT_EQ(events.size(), 5u);

  for (auto event : events) {
    protos::pbzero::SchedProcessFreeFtraceEvent::Decoder decoder(
        event.as_bytes());
    ASSERT_FALSE(decoder.has_comm());
  }
}

}  // namespace perfetto::trace_redaction
