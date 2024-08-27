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

#include "perfetto/base/logging.h"
#include "perfetto/public/compiler.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor {

struct SuspendResumeSliceParams {
  int32_t ts;
  int32_t tid;
  StringId event_type;
  StringId device_name;
  StringId driver_name;
  StringId callback_phase;
};

class SuspendResumeEventTracker : public Destructible {
 public:
  PERFETTO_ALWAYS_INLINE
  explicit SuspendResumeEventTracker(TraceProcessorContext* context)
      : context_(context) {}
  SuspendResumeEventTracker(const SuspendResumeEventTracker&) = delete;
  ~SuspendResumeEventTracker() override;

  PERFETTO_ALWAYS_INLINE
  uint32_t AddStartSlice(const SuspendResumeSliceParams& params) {
    auto* slices = context_->storage->mutable_suspend_resume_slice_table();

    auto utid = context_->process_tracker->GetOrCreateThread(params.tid);
    auto row_and_id = slices->Insert(
        {params.ts, /* duration */ -1, utid, params.event_type, params.device_name,
         params.driver_name, params.callback_phase});
    SuspendResumeId slice_id = row_and_id.id;
    return slices->FindById(slice_id)->ToRowNumber().row_number();
  }

  PERFETTO_ALWAYS_INLINE
  void ClosePendingSlice(uint32_t pending_slice_idx,
                         int64_t ts) {
    auto* slices = context_->storage->mutable_suspend_resume_slice_table();
    auto r = (*slices)[pending_slice_idx];
    r.set_dur(ts - r.ts());
  }

 private:
  TraceProcessorContext* const context_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_SUSPEND_RESUME_EVENT_TRACKER_H_
