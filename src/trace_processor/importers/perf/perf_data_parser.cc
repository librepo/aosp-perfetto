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
#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "src/trace_processor/importers/perf/perf_data_utils.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"

namespace perfetto {
namespace trace_processor {

PerfDataParser::PerfDataParser(TraceProcessorContext* context)
    : context_(context), tracker_(PerfDataTracker::GetOrCreate(context_)) {}

PerfDataParser::~PerfDataParser() = default;

PerfDataTracker::PerfSample PerfDataParser::ParseSample(TracePacketData tpd) {
  perf_utils::BlobReader reader(tpd.packet, 0);
  return tracker_->ParseSample(reader, 0);
}

void PerfDataParser::ParseTracePacket(int64_t, TracePacketData tpd) {
  const auto& callsites =
      context_->storage->mutable_stack_profile_callsite_table();
  const auto& frames = context_->storage->mutable_stack_profile_frame_table();
  base::ignore_result(callsites, frames);

  auto sample = ParseSample(std::move(tpd));
  tables::StackProfileFrameTable::Row row;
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
  sample.callchain.erase(sample.callchain.begin());

  uint64_t errors = 0;
  for (const auto& ips : sample.callchain) {
    auto status = tracker_->FindMapping(*sample.pid, ips);
    if (!status.ok()) {
      errors++;
      PERFETTO_ELOG("error ips: %lu", ips);
      continue;
    }
  }

  if (errors != 0) {
    PERFETTO_ELOG("Errors");
  }
}

}  // namespace trace_processor
}  // namespace perfetto
