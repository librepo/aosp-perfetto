/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/traceconv/perf_to_trace.h"
#include <cstddef>
#include <cstdint>
#include <string>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/iterator.h"
#include "perfetto/trace_processor/trace_processor.h"
#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/common/perf_events.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/trace_packet_defaults.pbzero.h"
#include "src/traceconv/utils.h"

namespace perfetto {
namespace trace_to_text {
namespace {

using perfetto::protos::pbzero::TracePacket;
using protos::pbzero::Callstack;
using protos::pbzero::InternedData;
using protos::pbzero::Profiling;
using protos::pbzero::TracePacketDefaults;

uint8_t HexToBinary(char c) {
  switch (c) {
    case '0':
      return 0x0;
    case '1':
      return 0x1;
    case '2':
      return 0x2;
    case '3':
      return 0x3;
    case '4':
      return 0x4;
    case '5':
      return 0x5;
    case '6':
      return 0x6;
    case '7':
      return 0x7;
    case '8':
      return 0x8;
    case '9':
      return 0x9;
    case 'A':
    case 'a':
      return 0xA;
    case 'B':
    case 'b':
      return 0xB;
    case 'C':
    case 'c':
      return 0xC;
    case 'D':
    case 'd':
      return 0xD;
    case 'E':
    case 'e':
      return 0xE;
    case 'F':
    case 'f':
      return 0xF;
    default:
      PERFETTO_CHECK(false);
  }
}

std::string HexToBinary(std::string hex_str) {
  PERFETTO_CHECK(hex_str.size() % 2 == 0);
  std::string res;
  res.reserve(hex_str.size() / 2);
  for (size_t i = 0; i < hex_str.size(); i += 2) {
    int bin = (HexToBinary(hex_str[i]) << 4) | HexToBinary(hex_str[i + 1]);
    res.push_back(static_cast<char>(bin));
  }
  return res;
}

class Interner {
 public:
  static void InternPerfSession(uint32_t perf_session_id,
                                trace_processor::TraceProcessor& tp,
                                InternedData& interned_data) {
    Interner interner(perf_session_id, &tp, &interned_data);
    interner.InternMappings();
    interner.InternFrames();
    interner.InternCallstacks();
  }

  static void CreateTraceProcessorHelperTables(
      trace_processor::TraceProcessor& tp) {
    std::cout << "CreateTraceProcessorHelperTables: enter" << std::endl;
    constexpr const char* kQuery = R"(
DROP TABLE IF EXISTS materialized_stacks;
CREATE TABLE materialized_stacks AS
WITH
  leaf_callsites AS (
    SELECT DISTINCT perf_session_id, callsite_id
FROM perf_sample
  ),
  stack AS (
    SELECT
      s.perf_session_id,
      c.id AS callstack_id,
      c.parent_id,
      c.frame_id,
      c.depth
    FROM
      leaf_callsites AS s,
      stack_profile_callsite AS c
    ON (c.id = s.callsite_id)
    UNION ALL
    SELECT
      child.perf_session_id,
      child.callstack_id,
      parent.parent_id,
      parent.frame_id,
      parent.depth
    FROM
      stack AS child,
      stack_profile_callsite AS parent
    ON (parent.id = child.parent_id)
  )
SELECT * FROM stack;

CREATE INDEX materialized_stacks_ids 
  ON materialized_stacks(perf_session_id, callstack_id, depth);
)";
    auto it = tp.ExecuteQuery(kQuery);
    while (it.Next())
      ;
    PERFETTO_CHECK(it.Status().ok());
    std::cout << "CreateTraceProcessorHelperTables: leave" << std::endl;
  }

 private:
  explicit Interner(uint32_t perf_session_id,
                    trace_processor::TraceProcessor* tp,
                    InternedData* interned_data)
      : perf_session_id_(perf_session_id),
        tp_(*tp),
        interned_data_(*interned_data) {}

  void InternMappings() {
    auto it = tp_.ExecuteQuery(R"(
      SELECT
        id,
        build_id,
        exact_offset,
        start_offset,
        start,
        end,
        load_bias,
        name
      FROM stack_profile_mapping
      WHERE
        id IN (
          SELECT DISTINCT f.mapping
          FROM
            stack_profile_frame AS f,
            materialized_stacks AS s
          ON (s.frame_id = f.id)
          WHERE
            perf_session_id = )" +
                               std::to_string(perf_session_id_) + ")");

    while (it.Next()) {
      uint64_t iid = static_cast<uint64_t>(it.Get(0).AsLong()) + 1;
      std::string build_id = HexToBinary(it.Get(1).AsString());
      uint64_t exact_offset = static_cast<uint64_t>(it.Get(2).AsLong());
      uint64_t start_offset = static_cast<uint64_t>(it.Get(3).AsLong());
      uint64_t start = static_cast<uint64_t>(it.Get(4).AsLong());
      uint64_t end = static_cast<uint64_t>(it.Get(5).AsLong());
      uint64_t load_bias = static_cast<uint64_t>(it.Get(6).AsLong());
      std::string name = it.Get(7).AsString();

      auto build_id_iid = InternBuildId(build_id);
      std::vector<uint64_t> path_string_iids;
      for (const auto& part : base::SplitString(name, "/")) {
        InternPathStringId(part);
      }

      auto* mapping = interned_data_.add_mappings();
      mapping->set_iid(iid);
      mapping->set_build_id(build_id_iid);
      mapping->set_exact_offset(exact_offset);
      mapping->set_start_offset(start_offset);
      mapping->set_start(start);
      mapping->set_end(end);
      mapping->set_load_bias(load_bias);
      for (auto path_string_iid : path_string_iids) {
        mapping->add_path_string_ids(path_string_iid);
      }
    }
    PERFETTO_CHECK(it.Status().ok());
  }

  void InternFrames() {
    std::cout << "write frames" << std::endl;
    auto it = tp_.ExecuteQuery(R"(
      SELECT
        id,
        name,
        mapping,
        rel_pc
      FROM stack_profile_frame
      WHERE
        id IN (
          SELECT DISTINCT frame_id
          FROM materialized_stacks
          WHERE
            perf_session_id = )" +
                               std::to_string(perf_session_id_) + ")");

    while (it.Next()) {
      uint64_t iid = static_cast<uint64_t>(it.Get(0).AsLong()) + 1;
      std::string name = it.Get(1).AsString();
      uint64_t mapping_iid = static_cast<uint64_t>(it.Get(2).AsLong()) + 1;
      uint64_t rel_pc = static_cast<uint64_t>(it.Get(3).AsLong());

      auto function_name_iid = InternFunctionName(name);

      auto* frame = interned_data_.add_frames();
      frame->set_iid(iid);
      frame->set_function_name_id(function_name_iid);
      frame->set_mapping_id(mapping_iid);
      frame->set_rel_pc(rel_pc);
    }
  }

  void InternCallstacks() {
    std::cout << "write callstacks" << std::endl;
    auto it = tp_.ExecuteQuery(R"(
      SELECT
        callstack_id,
        frame_id
      FROM
        materialized_stacks
      WHERE
        perf_session_id = )" + std::to_string(perf_session_id_) +
                               R"(
      ORDER BY
        callstack_id,
        depth ASC )");

    std::optional<uint64_t> last_iid;
    Callstack* callstack = nullptr;

    while (it.Next()) {
      uint64_t iid = static_cast<uint64_t>(it.Get(0).AsLong()) + 1;
      uint64_t frame_iid = static_cast<uint64_t>(it.Get(1).AsLong()) + 1;

      if (iid != last_iid) {
        last_iid = iid;
        callstack = interned_data_.add_callstacks();
        callstack->set_iid(iid);
      }
      callstack->add_frame_ids(frame_iid);
    }
    PERFETTO_CHECK(it.Status().ok());
  }

  uint64_t InternBuildId(const std::string build_id) {
    if (auto it = build_ids_.Find(build_id); it) {
      return *it;
    }
    uint64_t iid = next_build_id_iid++;
    auto* interned_string = interned_data_.add_build_ids();
    interned_string->set_iid(iid);
    interned_string->set_str(build_id);
    build_ids_.Insert(build_id, iid);
    return iid;
  }

  uint64_t InternFunctionName(const std::string function_name) {
    if (auto it = function_names_.Find(function_name); it) {
      return *it;
    }
    uint64_t iid = next_function_name_iid++;
    auto* interned_string = interned_data_.add_function_names();
    interned_string->set_iid(iid);
    interned_string->set_str(function_name);
    function_names_.Insert(function_name, iid);
    return iid;
  }

  uint64_t InternPathStringId(const std::string& path_string) {
    if (auto it = path_strings_.Find(path_string); it) {
      return *it;
    }
    uint64_t iid = next_path_string_iid++;
    auto* interned_string = interned_data_.add_mapping_paths();
    interned_string->set_iid(iid);
    interned_string->set_str(path_string);
    path_strings_.Insert(path_string, iid);
    return iid;
  }

  const uint32_t perf_session_id_;
  trace_processor::TraceProcessor& tp_;
  InternedData& interned_data_;
  base::FlatHashMap<std::string, uint64_t> build_ids_;
  uint64_t next_build_id_iid{1};
  base::FlatHashMap<std::string, uint64_t> path_strings_;
  uint64_t next_path_string_iid{1};
  base::FlatHashMap<std::string, uint64_t> function_names_;
  uint64_t next_function_name_iid{1};
};

Profiling::CpuMode ToCpuMode(const std::string& str) {
  if (str == "kernel") {
    return Profiling::MODE_KERNEL;
  }
  if (str == "user") {
    return Profiling::MODE_USER;
  }
  if (str == "hypervisor") {
    return Profiling::MODE_HYPERVISOR;
  }
  if (str == "guest_kernel") {
    return Profiling::MODE_GUEST_KERNEL;
  }
  if (str == "guest_user") {
    return Profiling::MODE_GUEST_USER;
  }

  return Profiling::MODE_UNKNOWN;
}

class TraceDumper {
 public:
  static std::string Dump(trace_processor::TraceProcessor& tp) {
    protozero::HeapBuffered<perfetto::protos::pbzero::Trace> trace;
    TraceDumper(&tp, trace.get()).WritePackets();
    return trace.SerializeAsString();
  }

 private:
  TraceDumper(trace_processor::TraceProcessor* tp,
              perfetto::protos::pbzero::Trace* trace)
      : tp_(*tp), trace_(*trace) {}

  std::vector<uint32_t> GetPerfSessionIds() {
    auto it = tp_.ExecuteQuery(R"(
    SELECT DISTINCT perf_session_id FROM perf_sample;
  )");

    std::vector<uint32_t> perf_session_ids;
    while (it.Next()) {
      perf_session_ids.push_back(static_cast<uint32_t>(it.Get(0).AsLong()));
    }
    return perf_session_ids;
  }

  void WriteTracePacketDefaults(uint32_t perf_session_id,
                                TracePacketDefaults& defaults) {
    defaults.set_timestamp_clock_id(
        ::perfetto::protos::pbzero::BUILTIN_CLOCK_MONOTONIC);

    auto it = tp_.ExecuteQuery(R"(
    SELECT name FROM perf_counter_track WHERE perf_session_id = )" +
                               std::to_string(perf_session_id));

    PERFETTO_CHECK(it.Next());

    std::string counter_name = it.Get(0).AsString();
    PERFETTO_CHECK(!it.Next());

    auto* timebase = defaults.set_perf_sample_defaults()->set_timebase();
    timebase->set_name(counter_name);
  }
  TracePacket* AddPacket(uint32_t perf_session_id) {
    auto* packet = trace_.add_packet();
    packet->set_trusted_packet_sequence_id(perf_session_id + 1);
    packet->set_sequence_flags(TracePacket::SEQ_NEEDS_INCREMENTAL_STATE);
    return packet;
  }

  void WritePerfSamples(uint32_t perf_session_id) {
    auto it = tp_.ExecuteQuery(R"(
        SELECT
          s.ts,
          p.pid,
          t.tid,
          s.cpu,
          s.cpu_mode,
          s.callsite_id,
          c.value
        FROM
          perf_sample AS s,
          perf_counter_track AS track
            ON (s.perf_session_id = track.perf_session_id AND
                s.cpu = track.cpu),
          counter AS c
            ON (track.id = c.track_id AND c.ts = s.ts),
          thread AS t USING (utid),
          process AS p USING (upid)
        WHERE
          s.perf_session_id = )" +
                               std::to_string(perf_session_id));

    while (it.Next()) {
      uint64_t ts = static_cast<uint64_t>(it.Get(0).AsLong());
      uint32_t pid = static_cast<uint32_t>(it.Get(1).AsLong());
      uint32_t tid = static_cast<uint32_t>(it.Get(2).AsLong());
      uint32_t cpu = static_cast<uint32_t>(it.Get(3).AsLong());
      std::string cpu_mode = it.Get(4).AsString();
      uint64_t callsite_iid = static_cast<uint64_t>(it.Get(5).AsLong()) + 1;
      uint64_t count = static_cast<uint64_t>(it.Get(6).AsDouble());

      auto* packet = AddPacket(perf_session_id);
      packet->set_timestamp(ts);
      auto* sample = packet->set_perf_sample();
      sample->set_pid(pid);
      sample->set_tid(tid);
      sample->set_cpu(cpu);
      sample->set_cpu_mode(ToCpuMode(cpu_mode));
      sample->set_callstack_iid(callsite_iid);
      sample->set_timebase_count(count);
    }
    PERFETTO_CHECK(it.Status().ok());
  }

  void InitializePacketSequence(uint32_t perf_session_id) {
    auto* packet = trace_.add_packet();
    packet->set_trusted_packet_sequence_id(perf_session_id + 1);
    packet->set_first_packet_on_sequence(true);
    packet->set_sequence_flags(TracePacket::SEQ_INCREMENTAL_STATE_CLEARED);
    WriteTracePacketDefaults(perf_session_id,
                             *packet->set_trace_packet_defaults());
    Interner::InternPerfSession(perf_session_id, tp_,
                                *packet->set_interned_data());
  }

  void WritePackets() {
    for (uint32_t perf_session_id : GetPerfSessionIds()) {
      std::cout << "Perf sessions_id" << std::endl;
      InitializePacketSequence(perf_session_id);
      WritePerfSamples(perf_session_id);
    }
  }

  trace_processor::TraceProcessor& tp_;
  perfetto::protos::pbzero::Trace& trace_;
};

}  // namespace

int PerfToTrace(std::istream* input, std::ostream* output) {
  trace_processor::Config config;
  std::unique_ptr<trace_processor::TraceProcessor> tp =
      trace_processor::TraceProcessor::CreateInstance(config);

  if (!ReadTraceUnfinalized(tp.get(), input))
    PERFETTO_FATAL("Failed to read trace.");

  tp->Flush();
  tp->NotifyEndOfFile();
  Interner::CreateTraceProcessorHelperTables(*tp);
  *output << TraceDumper::Dump(*tp);

  return 0;
}

}  // namespace trace_to_text
}  // namespace perfetto
