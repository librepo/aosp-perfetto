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

#include "src/trace_processor/gpu_track_tracker.h"

namespace perfetto {
namespace trace_processor {

GpuTrackTracker::GpuTrackTracker(TraceProcessorContext* context)
    : context_(context) {}

TrackId GpuTrackTracker::GetOrCreateTrack(SourceIdTuple id_tuple) {
  auto it = tracks_.find(id_tuple);
  if (it != tracks_.end())
    return it->second;

  TrackId track_id = context_->storage->mutable_track_table()->Insert(
      tables::TrackTable::Row(id_tuple.name));
  context_->storage->mutable_gpu_track_table()->Insert(
      tables::GpuTrackTable::Row(track_id, id_tuple.scope, id_tuple.context));
  tracks_[id_tuple] = track_id;
  return track_id;
}

}  // namespace trace_processor
}  // namespace perfetto
