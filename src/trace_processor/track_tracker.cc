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

TrackId TrackTracker::UpdateDescriptorTrack(uint64_t uuid,
                                            StringId name,
                                            base::Optional<UniquePid> upid,
                                            base::Optional<UniqueTid> utid) {
  TrackId track_id = 0u;
  auto it = descriptor_tracks_.find(uuid);
  if (it != descriptor_tracks_.end()) {
    track_id = it->second;
  } else {
    track_id = context_->storage->mutable_track_table()->Insert(
        tables::TrackTable::Row());
    descriptor_tracks_[uuid] = track_id;
  }

  context_->storage->mutable_track_table()->SetName(track_id, name);
  if (utid) {
    context_->storage->mutable_track_table()->SetScope(track_id,
                                                       TrackScope::kThread);
    context_->storage->mutable_track_table()->SetScopeUtid(track_id, *utid);

    if (descriptor_tracks_by_utid_.find(*utid) ==
        descriptor_tracks_by_utid_.end()) {
      descriptor_tracks_by_utid_[*utid] = track_id;
    }
  } else if (upid) {
    context_->storage->mutable_track_table()->SetScope(track_id,
                                                       TrackScope::kProcess);
    context_->storage->mutable_track_table()->SetScopeUpid(track_id, *upid);
  }
}

base::Optional<TrackId> TrackTracker::GetDescriptorTrack(uint64_t uuid) const {
  auto it = descriptor_tracks_.find(uuid);
  if (it == descriptor_tracks_.end()) {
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
    tables::TrackTable::Row row;
    row.scope = TrackScope::kThread;
    row.utid = utid;
    track_id = context_->storage->mutable_track_table()->Insert(row);
  }
  return track_id;
}

TrackId TrackTracker::GetOrCreateDefaultDescriptorTrack() {
  TrackId track_id = 0u;
  auto it = descriptor_tracks_.find(kDefaultDescriptorTrackUuid);
  if (it != descriptor_tracks_.end()) {
    track_id = it->second;
  } else {
    tables::TrackTable::Row row;
    row.name = default_descriptor_track_name_id_;
    track_id = context_->storage->mutable_track_table()->Insert(row);
    descriptor_tracks_[kDefaultDescriptorTrackUuid] = track_id;
  }
  return track_id;
}

TrackId TrackTracker::GetOrCreateLegacyAsyncTrack(SourceIdTuple id_tuple,
                                                  StringId track_name) {
  PERFETTO_DCHECK(id_tuple.scope == VirtualTrackScope::kProcess ||
                  id_tuple.upid == 0);

  auto it = legacy_async_tracks_.find(id_tuple);
  if (it != legacy_async_tracks_.end())
    return it->second;

  TrackId track_id = context_->storage->mutable_track_table()->Insert(
      tables::TrackTable::Row(track_name));
  context_->storage->mutable_virtual_tracks()->AddVirtualTrack(
      track_id, id_tuple.scope, id_tuple.upid);
  legacy_async_tracks_[id_tuple] = track_id;
  return track_id;
}

}  // namespace trace_processor
}  // namespace perfetto
