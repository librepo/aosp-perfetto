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

// static
constexpr TrackId TrackTracker::kDefaultDescriptorTrackUuid;

TrackTracker::TrackTracker(TraceProcessorContext* context)
    : context_(context),
      default_descriptor_track_name_id_(
          context_->storage->InternString("Default Track")) {}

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

TrackId TrackTracker::UpdateDescriptorTrack(uint64_t uuid,
                                            StringId name,
                                            base::Optional<UniquePid> upid,
                                            base::Optional<UniqueTid> utid) {
  TrackScopeTuple scope;
  scope.scope = "descriptor";
  scope.source_id = static_cast<int64_t>(uuid);

  auto it = tracks_.find(scope);
  if (it != tracks_.end()) {
    // Update existing track for |uuid|.
    TrackId track_id = it->second;
    context_->storage->mutable_track_table()->mutable_name()->Set(track_id,
                                                                  name);

#if PERFETTO_DLOG_IS_ON()
    if (upid) {
      // Verify that upid didn't change.
      auto scoped_track_row =
          context_->storage->scoped_track_table().id().IndexOf(
              SqlValue::Long(track_id));
      if (!scoped_track_row) {
        PERFETTO_DLOG("Can't update non-scoped track with uuid %" PRIu64
                      " to a scoped track.",
                      uuid);
      } else {
        auto old_upid =
            context_->storage->scoped_track_table().upid()[*scoped_track_row];
        if (!old_upid || old_upid != upid) {
          PERFETTO_DLOG("Ignoring upid change for track with uuid %" PRIu64
                        " from %" PRIu32 " to %" PRIu32 ".",
                        uuid, old_upid ? *old_upid : 0u, *upid);
        }
      }
    }

    if (utid) {
      // Verify that utid didn't change.
      auto thread_track_row =
          context_->storage->thread_track_table().id().IndexOf(
              SqlValue::Long(track_id));
      if (!thread_track_row) {
        PERFETTO_DLOG("Can't update non-thread track with uuid %" PRIu64
                      " to a thread track.",
                      uuid);
      } else {
        auto old_utid =
            context_->storage->thread_track_table().utid()[*thread_track_row];
        if (!old_utid || *old_utid != utid) {
          PERFETTO_DLOG("Ignoring utid change for track with uuid %" PRIu64
                        " from %" PRIu32 " to %" PRIu32 ".",
                        uuid, old_utid ? *old_utid : 0u, *utid);
        }
      }
    }
#endif  // PERFETTO_DLOG_IS_ON()

    return track_id;
  }

  if (utid) {
    // Update existing track for the thread if we have previously created one
    // in GetOrCreateDescriptorTrackForThread().
    auto utid_it = descriptor_tracks_by_utid_.find(*utid);
    if (utid_it != descriptor_tracks_by_utid_.end()) {
      TrackId track_id = utid_it->second;
      auto thread_track_row =
          context_->storage->thread_track_table().id().IndexOf(
              SqlValue::Long(track_id));
      if (thread_track_row && !context_->storage->thread_track_table()
                                   .descriptor_uuid()[*thread_track_row]) {
        tracks_[scope] = track_id;
        return track_id;
      }
    }

    // New thread track.
    tables::ThreadTrackTable::Row row(name, static_cast<int64_t>(uuid), upid,
                                      utid);
    TrackId track_id =
        context_->storage->mutable_thread_track_table()->Insert(row);
    tracks_[scope] = track_id;
    if (descriptor_tracks_by_utid_.find(*utid) ==
        descriptor_tracks_by_utid_.end()) {
      descriptor_tracks_by_utid_[*utid] = track_id;
    }
    return track_id;
  }

  // New async track.
  tables::AsyncTrackTable::Row row(name, static_cast<int64_t>(uuid), upid);
  TrackId track_id =
      context_->storage->mutable_async_track_table()->Insert(row);
  tracks_[scope] = track_id;
  return track_id;
}

base::Optional<TrackId> TrackTracker::GetDescriptorTrack(uint64_t uuid) const {
  TrackScopeTuple scope;
  scope.scope = "descriptor";
  scope.source_id = static_cast<int64_t>(uuid);

  auto it = tracks_.find(scope);
  if (it == tracks_.end()) {
    return base::nullopt;
  }
  return it->second;
}

TrackId TrackTracker::GetOrCreateDescriptorTrackForThread(UniqueTid utid) {
  TrackId track_id = 0;
  auto it = descriptor_tracks_by_utid_.find(utid);
  if (it != descriptor_tracks_by_utid_.end()) {
    track_id = it->second;
  } else {
    // TODO(eseckler): How should this track receive its name?
    tables::ThreadTrackTable::Row row;
    row.name = 0;
    row.utid = utid;
    track_id = context_->storage->mutable_thread_track_table()->Insert(row);
    descriptor_tracks_by_utid_[utid] = track_id;
  }
  return track_id;
}

TrackId TrackTracker::GetOrCreateDefaultDescriptorTrack() {
  base::Optional<TrackId> opt_track_id =
      GetDescriptorTrack(kDefaultDescriptorTrackUuid);
  if (opt_track_id)
    return *opt_track_id;

  TrackScopeTuple scope;
  scope.scope = "descriptor";
  scope.source_id = static_cast<int64_t>(kDefaultDescriptorTrackUuid);

  tables::TrackTable::Row row(default_descriptor_track_name_id_,
                              kDefaultDescriptorTrackUuid);
  TrackId track_id = context_->storage->mutable_track_table()->Insert(row);
  tracks_[scope] = track_id;
  return track_id;
}

}  // namespace trace_processor
}  // namespace perfetto
