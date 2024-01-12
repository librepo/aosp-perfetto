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

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/primitives/inflate_compact_sched_intern_table/primitive.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::trace_redaction {

namespace {

/**
 * "jank_high_cpu.compact_sched.pftrace" is a modified trace which has one
 * packet, a single ftrace compact_sched packet.
 */
constexpr std::string_view kTracePath =
    "test/data/trace_redaction/jank_high_cpu.compact_sched.pftrace";

base::StatusOr<std::string> LoadProto() {
  const std::basic_string<char> relative_path(kTracePath.cbegin(),
                                              kTracePath.cend());

  const auto& path = perfetto::base::GetTestDataPath(relative_path);

  base::ScopedFstream f(std::fopen(path.c_str(), "re"));

  if (!f) {
    return base::ErrStatus("Failed to open proto file.");
  }

  std::string trace_proto;

  if (!base::ReadFileStream(*f, &trace_proto)) {
    return base::ErrStatus("Failed to read proto file.");
  }

  return trace_proto;
}

}  // namespace

TEST(InflateCompactSchedInternTable, EveryCommValueIsUnique) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  // The trace has one packet and that packet has a compact_sched.
  const auto& compact_sched =
      trace.packet().at(0).ftrace_events().compact_sched();

  // Make sure there are entries in both tables to ensure the trace meets the
  // requirements of the test.
  ASSERT_NE(compact_sched.waking_comm_index_size(), 0);
  ASSERT_NE(compact_sched.switch_next_comm_index_size(), 0);

  Context context;

  auto result = InflateCompactSchedInternTable(&context, &trace);
  ASSERT_TRUE(result.ok());

  // When inflating, values should not be shared within each collection but
  // also across collections.
  std::vector<uint32_t> combined_comms(compact_sched.waking_comm_index());
  combined_comms.insert(combined_comms.end(),
                        compact_sched.switch_next_comm_index().begin(),
                        compact_sched.switch_next_comm_index().end());

  std::sort(combined_comms.begin(), combined_comms.end());

  for (size_t i = 1; i < combined_comms.size(); i++) {
    ASSERT_GT(combined_comms[i], combined_comms[i - 1]);
  }
}

TEST(InflateCompactSchedInternTable, OneInternEntryPerCommValue) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  // The trace has one packet and that packet has a compact_sched.
  const auto& compact_sched =
      trace.packet().at(0).ftrace_events().compact_sched();

  // Make sure there are entries in both tables to ensure the trace meets the
  // requirements of the test.
  ASSERT_NE(compact_sched.waking_comm_index_size(), 0);
  ASSERT_NE(compact_sched.switch_next_comm_index_size(), 0);

  trace_redaction::Context context;

  auto result = InflateCompactSchedInternTable(&context, &trace);
  ASSERT_TRUE(result.ok());

  int total_comm_size = compact_sched.waking_comm_index_size() +
                        compact_sched.switch_next_comm_index_size();

  ASSERT_EQ(compact_sched.intern_table_size(), total_comm_size);
}

}  // namespace perfetto::trace_redaction
