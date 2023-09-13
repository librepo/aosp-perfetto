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

#include "src/trace_processor/importers/ftrace/gpu_work_period_tracker.h"

#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/power.pbzero.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"

namespace perfetto {
namespace trace_processor {

GpuWorkPeriodTracker::GpuWorkPeriodTracker(TraceProcessorContext* context)
    : context_(context),
      gpu_work_period_scope_id_(
          context->storage->InternString("gpu_work_period")),
      gpu_work_period_desc_id_(
          context->storage->InternString("A GPU work period")) {}

void GpuWorkPeriodTracker::ParseGpuWorkPeriodEvent(protozero::ConstBytes blob) {
  protos::pbzero::GpuWorkPeriodFtraceEvent::Decoder evt(blob.data, blob.size);

  uint32_t uid = evt.uid();
  StringId uid_name = GetProcessNameFromUid(uid);

  base::StackString<255> slice_name(
      "Gpu %s", context_->storage->string_pool().Get(uid_name).c_str());
  auto slice_name_id =
      context_->storage->InternString(slice_name.string_view());

  tables::GpuTrackTable::Row track(slice_name_id);
  track.scope = gpu_work_period_scope_id_;
  track.description = gpu_work_period_desc_id_;

  TrackId track_id = context_->track_tracker->InternGpuTrack(track);

  int64_t duration =
      static_cast<int64_t>(evt.end_time_ns() - evt.start_time_ns());

  tables::SliceTable::Row row(static_cast<int64_t>(evt.start_time_ns()),
                              duration, track_id, kNullStringId, slice_name_id);
  context_->storage->mutable_slice_table()->Insert(row);
}

StringId GpuWorkPeriodTracker::GetProcessNameFromUid(uint32_t uid) {
  const auto& process_table = context_->storage->process_table();

  for (UniquePid upid = 0; upid < process_table.row_count(); upid++) {
    auto uid_opt = process_table.uid()[upid];

    if (uid_opt.has_value() && *uid_opt == uid) {
      auto pid_name_opt = process_table.name()[upid];
      if (pid_name_opt.has_value()) {
        return *pid_name_opt;
      }
    }
  }

  base::StackString<255> name("UID=%u", uid);
  return context_->storage->InternString(name.string_view());
}
}  // namespace trace_processor
}  // namespace perfetto
