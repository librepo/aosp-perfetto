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

#include "src/trace_processor/track_tracker.h"

namespace perfetto {
namespace trace_processor {

namespace {}

TrackTracker::TrackTracker(TraceProcessorContext* context)
    : context_(context) {}

TrackId TrackTracker::InternAsyncTrack(const tables::AsyncTrackTable::Row& row,
                                       StringId source_scope) {
  TrackScopeTuple tuple;
  tuple.type = row.type();
  tuple.source_id = row.async_id;

  tuple.scope = row.scope;
  switch (row.scope) {
    case TrackScope::kProcess:
      tuple.scope_id = row.upid;
      break;
    case TrackScope::kGlobal:
      break;
  }

  tuple.source_scope = source_scope;

  auto it = tracks_.find(tuple);
  if (it != tracks_.end())
    return it->second;

  auto id = context_->storage->mutable_async_track_table()->Insert(row);
  tracks_[tuple] = id;
  return id;
}

}  // namespace trace_processor
}  // namespace perfetto
