/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_LEGACY_V8_CPU_PROFILE_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_LEGACY_V8_CPU_PROFILE_TRACKER_H_

#include <cstdint>
#include <optional>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor {

// Tracks and stores tracks based on track types, ids and scopes.
class LegacyV8CpuProfileTracker {
 public:
  explicit LegacyV8CpuProfileTracker(TraceProcessorContext*);

  // Sets the start timestamp for the given event id.
  void SetStartTsForId(uint64_t event_id, int64_t ts);

  // Adds the callsite with for the given event id and given raw callsite id.
  base::Status AddCallsite(uint64_t event_id,
                           uint32_t raw_callsite_id,
                           std::optional<uint32_t> parent_raw_callsite_id,
                           uint32_t script_id,
                           base::StringView script_url,
                           base::StringView function_name);

  // Adds the sample with for the given event id and given raw callsite id.
  base::Status AddSample(int64_t ts, const LegacyV8CpuSample&);

 private:
  struct State {
    int64_t ts;
    base::FlatHashMap<uint32_t, CallsiteId> callsites;
  };
  base::FlatHashMap<uint64_t, State> state_by_event_id_;

  TraceProcessorContext* const context_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_LEGACY_V8_CPU_PROFILE_TRACKER_H_
