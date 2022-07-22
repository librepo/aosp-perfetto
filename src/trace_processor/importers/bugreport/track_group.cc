/*
 * Copyright (C) 2022 The Android Open Source Project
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
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/proto/async_track_set_tracker.h"

namespace perfetto {
namespace trace_processor {

static std::atomic<uint32_t> nextTgid(1);
static std::atomic<uint32_t> nextCookie(1);

StateTrack TrackGroup::CreateStateTrack(base::StringView name) {
  StringId track_name_id = context_->storage->InternString(name);
  auto track_set_id = context_->async_track_set_tracker->InternProcessTrackSet(
      upid_, track_name_id);
  return StateTrack{context_, track_set_id, nextCookie++};
}

CounterTrack TrackGroup::CreateCounterTrack(base::StringView name) {
  StringId track_name_id = context_->storage->InternString(name);
  auto track_set_id = context_->track_tracker->InternProcessCounterTrack(track_name_id, upid_);
  return CounterTrack{context_, track_set_id};
}

TrackGroup::TrackGroup(TraceProcessorContext* context, UniquePid upid)
    : context_(context), upid_(upid) {}

TrackGroup TrackGroupTracker::GetOrCreateTrackGroup(const std::string& name) {
  auto name_it = groups_.find(name);
  if (name_it != groups_.end()) {
    return name_it->second;
  }
  auto upid = context_->process_tracker->GetOrCreateProcess(nextTgid++);
  StringId name_id = context_->storage->InternString(base::StringView(name));
  context_->process_tracker->SetProcessNameIfUnset(upid, name_id);
  auto tg = TrackGroup(context_, upid);
  groups_.insert({name, tg});
  return tg;
}

TrackGroupTracker::TrackGroupTracker(TraceProcessorContext* context)
    : context_(context) {}

TrackGroupTracker::~TrackGroupTracker() {};

}  // namespace trace_processor
}  // namespace perfetto
