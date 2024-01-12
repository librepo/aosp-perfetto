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

#include <cstdio>
#include <fstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"
#include "src/base/test/utils.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/primitives/deflate_compact_sched_intern_table/primitive.h"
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

protos::gen::FtraceEventBundle_CompactSched* GetCompactSched(
    protos::gen::Trace* trace) {
  auto& packet = trace->mutable_packet()->front();
  return packet.mutable_ftrace_events()->mutable_compact_sched();
}

std::unordered_set<std::string> GetInternValues() {
  return {
      "rcuog/0", "rcuog/4", "rcuop/0", "rcuop/1",
      "rcuop/2", "rcuop/3", "rcuop/6", "rcuop/7",
  };
}

void OverrideValues(const std::unordered_set<std::string>& strings,
                    const std::string_view& replacement,
                    protos::gen::FtraceEventBundle_CompactSched* sched) {
  for (auto& comm : *sched->mutable_intern_table()) {
    if (strings.find(comm) != strings.end()) {
      comm.assign(replacement);
    }
  }
}

typedef const std::vector<uint32_t>& (*GetComms)(
    const protos::gen::FtraceEventBundle_CompactSched&);

const std::vector<uint32_t>& GetWakingComms(
    const protos::gen::FtraceEventBundle_CompactSched& sched) {
  return sched.waking_comm_index();
}

const std::vector<uint32_t>& GetSwitchNextComms(
    const protos::gen::FtraceEventBundle_CompactSched& sched) {
  return sched.switch_next_comm_index();
}

// TODO(vaage): Replace this with a paramertized test. This was only done to
//  get the CL up for initial review sooner.
void RunCommIndexGetUpdated(protos::gen::Trace* trace, GetComms get_comms) {
  auto* compact_sched = GetCompactSched(trace);

  // The trace has one packet and that packet has a compact_sched where the
  // intern table is know to contain:
  //
  //      intern_table: "rcuog/0"
  //      intern_table: "rcuog/4"
  //      intern_table: "rcuop/0"
  //      intern_table: "rcuop/1"
  //      intern_table: "rcuop/2"
  //      intern_table: "rcuop/3"
  //      intern_table: "rcuop/6"
  //      intern_table: "rcuop/7"
  const auto intern_values = GetInternValues();

  // These indexes (in no particular order) are the indexes pointing to the
  // strings returned by `GetInternValues()`.
  const std::unordered_set<uint32_t> comm_values = {12, 13, 30, 31,
                                                    32, 33, 52, 53};

  OverrideValues(intern_values, "rcuo*/*", compact_sched);

  // Copy by value. The values must not change between calls.
  const auto old_comm_values = get_comms(*compact_sched);

  Context context;
  auto status = DeflateCompactSchedInternTable(&context, trace);
  ASSERT_TRUE(status.ok());

  const auto& new_comm_values = get_comms(*compact_sched);
  ASSERT_EQ(old_comm_values.size(), new_comm_values.size());

  // All comm entries that used a `target_indexes` value, should be changed to
  // a single common value.
  std::unordered_set<uint32_t> seen;
  for (size_t i = 0; i < old_comm_values.size(); ++i) {
    const uint32_t comm_index = old_comm_values[i];

    if (comm_values.find(comm_index) != comm_values.end()) {
      seen.insert(new_comm_values[i]);
    }
  }
  ASSERT_EQ(seen.size(), 1u);
}

}  // namespace

TEST(DeflateCompactSchedInternTable, MatchingInternValuesMerge) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  const auto intern_values = GetInternValues();
  auto* compact_sched = GetCompactSched(&trace);

  OverrideValues(intern_values, "rcuo*/*", compact_sched);

  const auto table_size_before = trace.packet()
                                     .front()
                                     .ftrace_events()
                                     .compact_sched()
                                     .intern_table_size();

  Context context;
  auto status = DeflateCompactSchedInternTable(&context, &trace);
  ASSERT_TRUE(status.ok());

  const auto table_size_after = trace.packet()
                                    .front()
                                    .ftrace_events()
                                    .compact_sched()
                                    .intern_table_size();

  // 8 entries should become 1, so it's a drop by 7 and not by 8.
  ASSERT_EQ(table_size_before - table_size_after, 7);
}

TEST(DeflateCompactSchedInternTable, WakingCommIndexGetUpdated) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  RunCommIndexGetUpdated(&trace, GetWakingComms);
}

TEST(DeflateCompactSchedInternTable, SwitchNextCommIndexGetUpdated) {
  auto proto = LoadProto();
  ASSERT_TRUE(proto.ok());

  protos::gen::Trace trace;
  ASSERT_TRUE(trace.ParseFromString(proto.value()));

  RunCommIndexGetUpdated(&trace, GetSwitchNextComms);
}

}  // namespace perfetto::trace_redaction
