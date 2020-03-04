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

#include "src/trace_processor/binder_tracker.h"

#include "src/trace_processor/process_tracker.h"
#include "src/trace_processor/track_tracker.h"
#include "src/trace_processor/slice_tracker.h"
#include "perfetto/base/compiler.h"

namespace perfetto {
namespace trace_processor {

BinderTracker::BinderTracker(TraceProcessorContext* context)
    : context_(context) {}

BinderTracker::~BinderTracker() = default;

void BinderTracker::Transaction(int64_t ts, uint32_t tid, uint32_t dest_tgid, uint32_t dest_tid) {

  if (dest_tid == 0)
    return;

  UniqueTid src_utid = context_->process_tracker->GetOrCreateThread(tid);
  UniqueTid dest_utid = context_->process_tracker->GetOrCreateThread(dest_tid);
  //UniqueTid dest_upid = context_->process_tracker->GetOrCreateProcess(dest_tgid);
  //
  base::ignore_result(dest_tgid);


  TrackId track_id = context_->track_tracker->InternThreadTrack(src_utid);
  StringId name_id = context_->storage->InternString("binder");

  context_->slice_tracker->Begin(ts, track_id,  src_utid, RefType::kRefUtid, 0, name_id);
  waiting_[dest_utid] = src_utid;

}

void BinderTracker::TransactionReceived(int64_t ts, uint32_t dest_pid) {

  UniqueTid dest_utid = context_->process_tracker->GetOrCreateThread(dest_pid);
  //UniqueTid dest_upid = context_->process_tracker->GetOrCreateProcess(dest_tgid);
  //
  UniqueTid src_utid = waiting_[dest_utid];
  if (src_utid == 0)
    return;

  waiting_[dest_utid] = 0;

  StringId name_id = context_->storage->InternString("binder");
  TrackId track_id = context_->track_tracker->InternThreadTrack(src_utid);
  context_->slice_tracker->End(ts, track_id, 0, name_id);

}

void BinderTracker::Lock(int64_t ts, uint32_t pid) {
  base::ignore_result(ts);
  base::ignore_result(pid);
}

void BinderTracker::Locked(int64_t ts, uint32_t pid) {
  base::ignore_result(ts);
  base::ignore_result(pid);
}

void BinderTracker::Unlock(int64_t ts, uint32_t pid) {
  base::ignore_result(ts);
  base::ignore_result(pid);
}

void BinderTracker::TransactionAllocBuf(int64_t ts, uint32_t pid) {
  base::ignore_result(ts);
  base::ignore_result(pid);
}

}  // namespace trace_processor
}  // namespace perfetto
