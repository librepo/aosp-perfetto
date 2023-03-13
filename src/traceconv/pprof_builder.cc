/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "perfetto/profiling/pprof_builder.h"

#include <algorithm>
#include <cinttypes>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/trace_processor/iterator.h"
#include "perfetto/trace_processor/trace_processor.h"

// Quick hint on navigating the file:
// Conversions for both perf and heap profiles start with |TraceToPprof|.
// Non-shared logic is in the |heap_profile| and |perf_profile| namespaces.
//
// To build one or more profiles, first the callstack information is queried
// from the SQL tables, and converted into an in-memory representation by
// |PreprocessLocations|. Then an instance of |GProfileBuilder| is used to
// accumulate samples for that profile, and emit all additional information as a
// serialized proto. Only the entities referenced by that particular
// |GProfileBuilder| instance are emitted.
//
// See protos/third_party/pprof/profile.proto for the meaning of terms like
// function/location/line.

namespace perfetto {
namespace trace_to_text {
namespace {

using trace_processor::Iterator;

std::string GetHeapProfileQueryHeader(bool annotate_frames,
                                      uint64_t upid,
                                      uint64_t ts,
                                      const std::string& heap_name) {
  // TODO(fmayer): Figure out where negative callsite_id comes from.
  constexpr const char* kQuery = R"(
    WITH
      allocation AS (
        SELECT
          callsite_id,
          IIF(size >= 0, count, 0) AS total_objects,
          count AS unreleased_objects,
          IIF(size >= 0, size, 0) AS total_space,
          size AS unreleased_space
        FROM heap_profile_allocation
        WHERE
          callsite_id >= 0
          AND upid = ${upid}
          AND ts <= ${ts}
          AND heap_name = '${heap_name}'
      ),
      sample AS (
        SELECT
          STACK_FROM_STACK_PROFILE_CALLSITE(callsite_id, ${annotate_frames})
            as stack,
          SUM(total_objects) AS total_objects,
          SUM(unreleased_objects) AS unreleased_objects,
          SUM(total_space) AS total_space,
          SUM(unreleased_space) AS unreleased_space
        FROM allocation
        GROUP BY callsite_id
      )
)";

  std::string header = base::ReplaceAll(kQuery, "${annotate_frames}",
                                        annotate_frames ? "true" : "false");
  header = base::ReplaceAll(std::move(header), "${upid}", std::to_string(upid));
  header = base::ReplaceAll(std::move(header), "${ts}", std::to_string(ts));
  header = base::ReplaceAll(std::move(header), "${heap_name}", heap_name);
  PERFETTO_CHECK(header.find('$') == std::string::npos);

  return header;
}

std::string GetHeapProfileQuery(bool annotate_frames,
                                uint64_t upid,
                                uint64_t ts,
                                const std::string& heap_name) {
  std::string header =
      GetHeapProfileQueryHeader(annotate_frames, upid, ts, heap_name);

  if (base::StringView(heap_name) == "libc.malloc") {
    return header + R"(
      SELECT
        EXPERIMENTAL_PROFILE(
          stack,
          'Unreleased malloc count', 'count', unreleased_objects,
          'Total malloc count',      'count', total_objects,
          'Unreleased malloc size',  'bytes', unreleased_space,
          'Total malloc size',       'bytes', total_space)
      FROM sample
    )";
  }

  if (base::StringView(heap_name) == "com.android.art") {
    return header + R"(
      SELECT
        EXPERIMENTAL_PROFILE(
          stack,
          'Total allocation count', 'count', unreleased_objects,
          'Total allocation size',  'bytes', unreleased_space)
      FROM sample
    )";
  }

  return header + R"(
    SELECT
      EXPERIMENTAL_PROFILE(
        stack,
        'Unreleased count', 'count', unreleased_objects,
        'Total count',       'count', total_objects,
        'Unreleased size',   'bytes', unreleased_space,
        'Total size',        'bytes', total_space)
    FROM sample
  )";
}

base::Optional<int64_t> GetStatsEntry(
    trace_processor::TraceProcessor* tp,
    const std::string& name,
    base::Optional<uint64_t> idx = base::nullopt) {
  std::string query = "select value from stats where name == '" + name + "'";
  if (idx.has_value())
    query += " and idx == " + std::to_string(idx.value());

  auto it = tp->ExecuteQuery(query);
  if (!it.Next()) {
    if (!it.Status().ok()) {
      PERFETTO_DFATAL_OR_ELOG("Invalid iterator: %s",
                              it.Status().message().c_str());
      return base::nullopt;
    }
    // some stats are not present unless non-zero
    return base::make_optional(0);
  }
  return base::make_optional(it.Get(0).AsLong());
}

bool VerifyPIDStats(trace_processor::TraceProcessor* tp, uint64_t pid) {
  bool success = true;
  base::Optional<int64_t> stat =
      GetStatsEntry(tp, "heapprofd_buffer_corrupted", base::make_optional(pid));
  if (!stat.has_value()) {
    PERFETTO_DFATAL_OR_ELOG("Failed to get heapprofd_buffer_corrupted stat");
  } else if (stat.value() > 0) {
    success = false;
    PERFETTO_ELOG("WARNING: The profile for %" PRIu64
                  " ended early due to a buffer corruption."
                  " THIS IS ALWAYS A BUG IN HEAPPROFD OR"
                  " CLIENT MEMORY CORRUPTION.",
                  pid);
  }
  stat =
      GetStatsEntry(tp, "heapprofd_buffer_overran", base::make_optional(pid));
  if (!stat.has_value()) {
    PERFETTO_DFATAL_OR_ELOG("Failed to get heapprofd_buffer_overran stat");
  } else if (stat.value() > 0) {
    success = false;
    PERFETTO_ELOG("WARNING: The profile for %" PRIu64
                  " ended early due to a buffer overrun.",
                  pid);
  }

  stat = GetStatsEntry(tp, "heapprofd_rejected_concurrent", pid);
  if (!stat.has_value()) {
    PERFETTO_DFATAL_OR_ELOG("Failed to get heapprofd_rejected_concurrent stat");
  } else if (stat.value() > 0) {
    success = false;
    PERFETTO_ELOG("WARNING: The profile for %" PRIu64
                  " was rejected due to a concurrent profile.",
                  pid);
  }
  return success;
}

bool TraceToHeapPprof(trace_processor::TraceProcessor* tp,
                      std::vector<SerializedProfile>* output,
                      bool annotate_frames,
                      uint64_t target_pid,
                      const std::vector<uint64_t>& target_timestamps) {
  bool any_fail = false;
  Iterator it = tp->ExecuteQuery(R"(
    SELECT DISTINCT hpa.upid, hpa.ts, p.pid, hpa.heap_name
    FROM
      heap_profile_allocation hpa,
      process p
    WHERE p.upid = hpa.upid;
  )");
  while (it.Next()) {
    uint64_t upid = static_cast<uint64_t>(it.Get(0).AsLong());
    uint64_t ts = static_cast<uint64_t>(it.Get(1).AsLong());
    uint64_t profile_pid = static_cast<uint64_t>(it.Get(2).AsLong());
    const char* heap_name = it.Get(3).AsString();
    if ((target_pid > 0 && profile_pid != target_pid) ||
        (!target_timestamps.empty() &&
         std::find(target_timestamps.begin(), target_timestamps.end(), ts) ==
             target_timestamps.end())) {
      continue;
    }

    if (!VerifyPIDStats(tp, profile_pid))
      any_fail = true;

    Iterator i = tp->ExecuteQuery(
        GetHeapProfileQuery(annotate_frames, upid, ts, heap_name));
    if (i.Next()) {
      output->emplace_back(SerializedProfile{
          ProfileType::kHeapProfile, profile_pid,
          std::string(reinterpret_cast<const char*>(i.Get(0).AsBytes()),
                      i.Get(0).bytes_count),
          heap_name});
    }

    PERFETTO_CHECK(!i.Next());

    if (!i.Status().ok()) {
      PERFETTO_DFATAL_OR_ELOG("Query failed: %s", i.Status().c_message());
      return false;
    }
  }

  if (!it.Status().ok()) {
    PERFETTO_DFATAL_OR_ELOG("Invalid iterator: %s",
                            it.Status().message().c_str());
    return false;
  }
  if (any_fail) {
    PERFETTO_ELOG(
        "One or more of your profiles had an issue. Please consult "
        "https://perfetto.dev/docs/data-sources/"
        "native-heap-profiler#troubleshooting");
  }
  return true;
}

struct ProcessInfo {
  uint64_t pid;
  std::vector<uint64_t> utids;
};

// Returns a map of upid -> {pid, utids[]} for sampled processes.
std::map<uint64_t, ProcessInfo> GetProcessMap(
    trace_processor::TraceProcessor* tp) {
  Iterator it = tp->ExecuteQuery(
      "select distinct process.upid, process.pid, thread.utid from perf_sample "
      "join thread using (utid) join process using (upid) where callsite_id is "
      "not null order by process.upid asc");
  std::map<uint64_t, ProcessInfo> process_map;
  while (it.Next()) {
    uint64_t upid = static_cast<uint64_t>(it.Get(0).AsLong());
    uint64_t pid = static_cast<uint64_t>(it.Get(1).AsLong());
    uint64_t utid = static_cast<uint64_t>(it.Get(2).AsLong());
    process_map[upid].pid = pid;
    process_map[upid].utids.push_back(utid);
  }
  if (!it.Status().ok()) {
    PERFETTO_DFATAL_OR_ELOG("Invalid iterator: %s",
                            it.Status().message().c_str());
    return {};
  }
  return process_map;
}

void LogTracePerfEventIssues(trace_processor::TraceProcessor* tp) {
  base::Optional<int64_t> stat = GetStatsEntry(tp, "perf_samples_skipped");
  if (!stat.has_value()) {
    PERFETTO_DFATAL_OR_ELOG("Failed to look up perf_samples_skipped stat");
  } else if (stat.value() > 0) {
    PERFETTO_ELOG(
        "Warning: the trace recorded %" PRIi64
        " skipped samples, which otherwise matched the tracing config. This "
        "would cause a process to be completely absent from the trace, but "
        "does *not* imply data loss in any of the output profiles.",
        stat.value());
  }

  stat = GetStatsEntry(tp, "perf_samples_skipped_dataloss");
  if (!stat.has_value()) {
    PERFETTO_DFATAL_OR_ELOG(
        "Failed to look up perf_samples_skipped_dataloss stat");
  } else if (stat.value() > 0) {
    PERFETTO_ELOG("DATA LOSS: the trace recorded %" PRIi64
                  " lost perf samples (within traced_perf). This means that "
                  "the trace is missing information, but it is not known "
                  "which profile that affected.",
                  stat.value());
  }

  // Check if any per-cpu ringbuffers encountered dataloss (as recorded by the
  // kernel).
  Iterator it = tp->ExecuteQuery(
      "select idx, value from stats where name == 'perf_cpu_lost_records' and "
      "value > 0 order by idx asc");
  while (it.Next()) {
    PERFETTO_ELOG(
        "DATA LOSS: during the trace, the per-cpu kernel ring buffer for cpu "
        "%" PRIi64 " recorded %" PRIi64
        " lost samples. This means that the trace is missing information, "
        "but it is not known which profile that affected.",
        static_cast<int64_t>(it.Get(0).AsLong()),
        static_cast<int64_t>(it.Get(1).AsLong()));
  }
  if (!it.Status().ok()) {
    PERFETTO_DFATAL_OR_ELOG("Invalid iterator: %s",
                            it.Status().message().c_str());
  }
}

std::string GetPerfProfileQuery(bool annotate_frames, uint64_t upid) {
  // Aggregate samples by upid when building profiles.
  constexpr const char* kQuery = R"(
    SELECT
      EXPERIMENTAL_PROFILE(
        STACK_FROM_STACK_PROFILE_CALLSITE(perf_sample.callsite_id),
        ${annotate_frames})
    FROM perf_sample
    JOIN thread
      USING (utid)
    JOIN process
      USING (upid)
    WHERE callsite_id IS NOT NULL AND process.upid = ${upid}
  )";

  std::string result = base::ReplaceAll(kQuery, "${annotate_frames}",
                                        annotate_frames ? "true" : "false");
  result = base::ReplaceAll(std::move(result), "${upid}", std::to_string(upid));
  PERFETTO_CHECK(result.find('$') == std::string::npos);
  return result;
}

// TODO(rsavitski): decide whether errors in |AddSample| should result in an
// empty profile (and/or whether they should make the overall conversion
// unsuccessful). Furthermore, clarify the return value's semantics for both
// perf and heap profiles.
bool TraceToPerfPprof(trace_processor::TraceProcessor* tp,
                      std::vector<SerializedProfile>* output,
                      bool annotate_frames,
                      uint64_t target_pid) {
  LogTracePerfEventIssues(tp);

  std::map<uint64_t, ProcessInfo> process_map = GetProcessMap(tp);
  for (const auto& p : process_map) {
    uint64_t upid = p.first;
    const ProcessInfo& process = p.second;

    if (target_pid != 0 && process.pid != target_pid)
      continue;

    Iterator it = tp->ExecuteQuery(GetPerfProfileQuery(annotate_frames, upid));
    if (it.Next()) {
      output->emplace_back(SerializedProfile{
          ProfileType::kPerfProfile, process.pid,
          std::string(reinterpret_cast<const char*>(it.Get(0).AsBytes()),
                      it.Get(0).bytes_count),
          ""});
    }

    PERFETTO_CHECK(!it.Next());

    if (!it.Status().ok()) {
      PERFETTO_DFATAL_OR_ELOG("Query failed: %s", it.Status().c_message());
      return false;
    }
  }
  return true;
}
}  // namespace

bool TraceToPprof(trace_processor::TraceProcessor* tp,
                  std::vector<SerializedProfile>* output,
                  ConversionMode mode,
                  uint64_t flags,
                  uint64_t pid,
                  const std::vector<uint64_t>& timestamps) {
  bool annotate_frames =
      flags & static_cast<uint64_t>(ConversionFlags::kAnnotateFrames);
  switch (mode) {
    case (ConversionMode::kHeapProfile):
      return TraceToHeapPprof(tp, output, annotate_frames, pid, timestamps);
    case (ConversionMode::kPerfProfile):
      return TraceToPerfPprof(tp, output, annotate_frames, pid);
  }
  PERFETTO_FATAL("unknown conversion option");  // for gcc
}

}  // namespace trace_to_text
}  // namespace perfetto
