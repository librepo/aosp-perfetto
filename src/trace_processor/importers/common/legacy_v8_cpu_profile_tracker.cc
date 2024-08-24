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

#include "src/trace_processor/importers/common/legacy_v8_cpu_profile_tracker.h"

#include <cstdint>
#include <optional>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/address_range.h"
#include "src/trace_processor/importers/common/create_mapping_params.h"
#include "src/trace_processor/importers/common/mapping_tracker.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor {

LegacyV8CpuProfileTracker::LegacyV8CpuProfileTracker(
    TraceProcessorContext* context)
    : context_(context) {}

void LegacyV8CpuProfileTracker::SetStartTsForId(uint64_t event_id, int64_t ts) {
  auto it_and_inserted = state_by_event_id_.Insert(
      event_id, State{ts, base::FlatHashMap<uint32_t, CallsiteId>()});
  it_and_inserted.first->ts = ts;
}

base::Status LegacyV8CpuProfileTracker::AddCallsite(
    uint64_t event_id,
    uint32_t raw_callsite_id,
    std::optional<uint32_t> parent_raw_callsite_id,
    uint32_t script_id,
    base::StringView script_url,
    base::StringView function_name) {
  auto* state = state_by_event_id_.Find(event_id);
  if (!state) {
    return base::ErrStatus("v8 profile id does not exist: cannot insert frame");
  }

  auto& mapping =
      context_->mapping_tracker->InternMemoryMapping(CreateMappingParams{
          AddressRange::FromStartAndSize(script_id, 1),
          0,
          0,
          0,
          script_url.ToStdString(),
          std::nullopt,
      });
  FrameId frame_id = mapping.InternFrame(0, function_name);
  CallsiteId callsite_id;
  if (parent_raw_callsite_id) {
    auto* parent_id = state->callsites.Find(*parent_raw_callsite_id);
    if (!parent_id) {
      return base::ErrStatus(
          "v8 profile parent id does not exist: cannot insert frame");
    }
    auto row =
        context_->storage->stack_profile_callsite_table().FindById(*parent_id);
    callsite_id = context_->stack_profile_tracker->InternCallsite(
        *parent_id, frame_id, row->depth() + 1);
  } else {
    callsite_id = context_->stack_profile_tracker->InternCallsite(std::nullopt,
                                                                  frame_id, 0);
  }
  auto it_and_inserted = state->callsites.Insert(raw_callsite_id, callsite_id);
  return it_and_inserted.second
             ? base::OkStatus()
             : base::ErrStatus("v8 profile: frame with id already exists");
}

base::Status LegacyV8CpuProfileTracker::AddSample(
    int64_t ts,
    const LegacyV8CpuSample& sample) {
  auto* state = state_by_event_id_.Find(sample.event_id);
  if (!state) {
    return base::ErrStatus(
        "v8 profile id does not exist: cannot compute timestamp from delta");
  }
  auto* id = state->callsites.Find(sample.raw_callsite_id);
  if (!id) {
    return base::ErrStatus("v8 callsite id does not exist: cannot add sample");
  }
  UniqueTid utid = context_->process_tracker->GetOrCreateThread(sample.tid);
  tables::CpuProfileStackSampleTable::Row sample_row(ts, *id, utid, 0);
  context_->storage->mutable_cpu_profile_stack_sample_table()->Insert(
      sample_row);
  return base::OkStatus();
}

}  // namespace perfetto::trace_processor
