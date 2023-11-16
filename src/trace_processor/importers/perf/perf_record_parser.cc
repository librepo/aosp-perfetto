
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

#include "src/trace_processor/importers/perf/perf_record_parser.h"
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/perf/perf_record.h"
#include "src/trace_processor/importers/perf/perf_tracker.h"
#include "src/trace_processor/importers/proto/profile_packet_utils.h"
#include "src/trace_processor/storage/trace_storage.h"

#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

PerfRecordParser::~PerfRecordParser() = default;

void PerfRecordParser::ParsePerfRecord(PerfRecord record) {
  if (!record.read.empty()) {
    for (const auto& entry : record.read) {
      // TODO(carlscab): We should index on the record.id which is the group
      // leader id. But that would break the existing importer in
      // profile_module.cc as it expects one perf_session_id to only have one
      // counter (one for each cpu, but for the same event).
      uint64_t event_id = entry.event_id.value_or(record.id);
      auto* session = context_.perf_tracker->GetPerfSession(event_id);
      session->InsertSample(record);
      session->GetCounter(event_id, record.cpu)
          ->AddCount(record.timestamp, static_cast<double>(entry.value));
    }
  } else if (record.period) {
    auto* session = context_.perf_tracker->GetPerfSession(record.id);
    session->InsertSample(record);
    session->GetCounter(record.id, record.cpu)
        ->AddDelta(record.timestamp, static_cast<double>(*record.period));
  }
}

}  // namespace trace_processor
}  // namespace perfetto
