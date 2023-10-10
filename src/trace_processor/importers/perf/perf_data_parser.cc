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

#include "src/trace_processor/importers/perf/perf_data_parser.h"

#include <cinttypes>
#include <limits>
#include <optional>
#include <string>
#include <vector>
#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "src/trace_processor/importers/perf/perf_data_utils.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"

namespace perfetto {
namespace trace_processor {

using FramesTable = tables::StackProfileFrameTable;
using CallsitesTable = tables::StackProfileCallsiteTable;

PerfDataParser::PerfDataParser(TraceProcessorContext* context)
    : context_(context), tracker_(PerfDataTracker::GetOrCreate(context_)) {}

PerfDataParser::~PerfDataParser() = default;

PerfDataTracker::PerfSample PerfDataParser::ParseSample(TracePacketData tpd) {
  perf_utils::BlobReader reader(tpd.packet, 0);
  return tracker_->ParseSample(reader, 0);
}

void PerfDataParser::ParseTracePacket(int64_t ts, TracePacketData tpd) {
  auto sample = ParseSample(std::move(tpd));
  if (sample.callchain.empty()) {
    return;
  }
  if (!sample.cpu.has_value()) {
    PERFETTO_FATAL("Sample without cpu");
  }
  if (!sample.pid.has_value()) {
    PERFETTO_FATAL("Sample without pid");
  }
  auto first_status =
      tracker_->FindMapping(*sample.pid, sample.callchain.front());
  if (first_status.ok()) {
    PERFETTO_FATAL("First instruction pointer should be from kernel space.");
  }
  // Remove the front of the callchain
  sample.callchain.erase(sample.callchain.begin());

  std::vector<FramesTable::Row> frame_rows;
  for (const uint64_t& ips : sample.callchain) {
    auto mapping_status = tracker_->FindMapping(*sample.pid, ips);
    if (!mapping_status.ok()) {
      PERFETTO_ELOG("%s", mapping_status.status().c_message());
      return;
    }
    auto mapping = *mapping_status;
    FramesTable::Row new_row;
    new_row.mapping = mapping.id;
    new_row.rel_pc = static_cast<int64_t>(ips - mapping.start);
  }

  // Insert frames
  const auto& frames = context_->storage->mutable_stack_profile_frame_table();
  std::vector<FramesTable::Id> frame_ids;
  for (const auto& row : frame_rows) {
    frame_ids.push_back(frames->Insert(row).id);
  }

  // Insert callsites
  const auto& callsites =
      context_->storage->mutable_stack_profile_callsite_table();
  std::reverse(frame_ids.begin(), frame_ids.end());

  std::optional<CallsitesTable::Id> parent_callsite_id = std::nullopt;
  std::optional<CallsitesTable::Id> leafmost_id = std::nullopt;

  for (uint32_t i = 0; i < frame_ids.size(); i++) {
    CallsitesTable::Row callsite_row;
    callsite_row.frame_id = frame_ids[i];
    callsite_row.depth = i;
    callsite_row.parent_id = parent_callsite_id;
    parent_callsite_id = callsites->Insert(callsite_row).id;
    if (!leafmost_id) {
      leafmost_id = parent_callsite_id;
    }
  }

  tables::StackSampleTable::Row stack_sample_row;
  stack_sample_row.callsite_id = *leafmost_id;
  stack_sample_row.ts = ts;
  context_->storage->mutable_stack_sample_table()->Insert(stack_sample_row);
}

}  // namespace trace_processor
}  // namespace perfetto
