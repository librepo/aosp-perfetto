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

#include "src/trace_processor/importers/bugreport/track_group.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/proto/async_track_set_tracker.h"

namespace perfetto {
namespace trace_processor {

static auto kNoOp = [](ArgsTracker::BoundInserter*) {};

void StateTrack::setState(int64_t ts, base::StringView state) {
  setState(ts, state,kNoOp);
}

void StateTrack::setState(int64_t ts,
                          base::StringView state,
                          EventTracker::SetArgsCallback args_callback) {
  StringId state_id = context_->storage->InternString(state);

  TrackId track_id =
      context_->async_track_set_tracker->End(track_set_id_, cookie_);
  context_->slice_tracker->End(ts - 1, track_id);
  track_id = context_->async_track_set_tracker->Begin(track_set_id_, cookie_);
  context_->slice_tracker->Begin(ts, track_id, kNullStringId, state_id, args_callback);
}

void StateTrack::clearState(int64_t ts) {
  TrackId track_id =
      context_->async_track_set_tracker->End(track_set_id_, cookie_);
  context_->slice_tracker->End(ts, track_id);
}

void StateTrack::createEvent(int64_t ts, base::StringView event) {
  createEvent(ts, event, kNoOp);
}

void StateTrack::createEvent(int64_t ts,
                             base::StringView event,
                             EventTracker::SetArgsCallback args_callback) {
  StringId name_id = context_->storage->InternString(event);
  auto track_id =
      context_->async_track_set_tracker->Scoped(track_set_id_, ts, 0);
  context_->slice_tracker->Scoped(ts, track_id, kNullStringId, name_id, 0,
                                  args_callback);
}

void CounterTrack::setValue(int64_t ts, double value) {
    context_->event_tracker->PushCounter(ts, value, track_id_);
}

}  // namespace trace_processor
}  // namespace perfetto
