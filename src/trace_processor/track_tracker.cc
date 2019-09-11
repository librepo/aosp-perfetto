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

TrackTracker::TrackTracker(TraceProcessorContext* context)
    : context_(context) {}

TrackTracker::~TrackTracker() = default;

TrackId TrackTracker::InternThreadTrack(
    const tables::ThreadTrackTable::Row& row) {
  TrackScopeTuple tuple;
  tuple.type = row.type();
  tuple.source_id = row.utid;

  auto it = tracks_.find(tuple);
  if (it != tracks_.end())
    return it->second;

  auto id = context_->storage->mutable_thread_track_table()->Insert(row);
  tracks_[tuple] = id;
  return id;
}

TrackId TrackTracker::InternChromeLegacySyncTrack(
    const tables::ChromeLegacySyncTrackTable::Row& row) {
  TrackScopeTuple tuple;
  tuple.type = row.type();
  tuple.source_id = 0;

  if (row.upid.has_value()) {
    tuple.scope = "process";
    tuple.scope_id = row.upid;
  } else {
    tuple.scope = "global";
  }

  auto it = tracks_.find(tuple);
  if (it != tracks_.end())
    return it->second;

  auto id =
      context_->storage->mutable_chrome_legacy_sync_track_table()->Insert(row);
  tracks_[tuple] = id;
  return id;
}

TrackId TrackTracker::InternAsyncTrack(const tables::AsyncTrackTable::Row& row,
                                       StringId source_scope) {
  TrackScopeTuple tuple;
  tuple.type = row.type();

  if (row.chrome_async_id.has_value()) {
    tuple.source_id = *row.chrome_async_id;
  } else if (row.fuchsia_correlation_id.has_value()) {
    tuple.source_id = *row.fuchsia_correlation_id;
  } else if (row.gpu_hwqueue_id.has_value()) {
    tuple.source_id = *row.gpu_hwqueue_id;
  } else if (row.graphics_frame_id.has_value()) {
    tuple.source_id = *row.graphics_frame_id;
  } else {
    PERFETTO_FATAL("No valid source id provided");
  }

  if (row.upid.has_value()) {
    tuple.scope = "process";
    tuple.scope_id = row.upid;
  } else {
    tuple.scope = "global";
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
