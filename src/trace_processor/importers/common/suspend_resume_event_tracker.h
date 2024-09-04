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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_SUSPEND_RESUME_EVENT_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_SUSPEND_RESUME_EVENT_TRACKER_H_

#include <cstdint>
#include <unordered_map>

#include "perfetto/base/logging.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor {

struct SuspendResumeSliceParams {
  int64_t ts;
  uint32_t tid;
  StringId event_type;
  StringId slice_display_name;
  StringId device_name;
  StringId driver_name;
  StringId callback_phase;
  TrackId track_id;
};

class SuspendResumeEventTracker : public Destructible {
 public:
  PERFETTO_ALWAYS_INLINE
  explicit SuspendResumeEventTracker(TraceProcessorContext* context)
      : context_(context),
        suspend_resume_name_id_(
            context->storage->InternString("Suspend/Resume Latency")) {}
  SuspendResumeEventTracker(const SuspendResumeEventTracker&) = delete;
  ~SuspendResumeEventTracker() override;

  PERFETTO_ALWAYS_INLINE
  void AddStartSlice(const SuspendResumeSliceParams& params) {
    SliceId slice_table_id = *(context_->slice_tracker->Begin(params.ts, params.track_id,
                                   suspend_resume_name_id_,
                                   params.slice_display_name));
    
    auto* slices = context_->storage->mutable_suspend_resume_slice_table();

    auto utid = context_->process_tracker->GetOrCreateThread(params.tid);
    auto row_and_id = slices->Insert(
        {params.ts, /* duration */ -1, utid, params.track_id, params.event_type,
         slice_table_id, params.device_name, params.driver_name,
         params.callback_phase});
    SuspendResumeId slice_id = row_and_id.id;
    uint32_t slice_idx = slices->FindById(slice_id)->ToRowNumber().row_number();
    track_id_to_slice_idx_[params.track_id] = slice_idx;
    
  }

  PERFETTO_ALWAYS_INLINE
  void ClosePendingSlice(TrackId pending_slice_track_id, int64_t ts) {
    auto* slices = context_->storage->mutable_suspend_resume_slice_table();
    auto r = (*slices)[track_id_to_slice_idx_[pending_slice_track_id]];
    r.set_dur(ts - r.ts());
    context_->slice_tracker->End(ts, pending_slice_track_id);
  }

 private:
  TraceProcessorContext* const context_;
  std::unordered_map<TrackId, uint32_t> track_id_to_slice_idx_;
  const StringId suspend_resume_name_id_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_SUSPEND_RESUME_EVENT_TRACKER_H_
