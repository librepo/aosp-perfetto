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

TrackId TrackTracker::InternFuchsiaAsyncTrack(
    const tables::FuchsiaAsyncTrackTable::Row& row) {
  FuchsiaAsyncTrackTuple tuple{row.correlation_id};

  auto it = fuchsia_async_tracks_.find(tuple);
  if (it != fuchsia_async_tracks_.end())
    return it->second;

  auto id = context_->storage->mutable_fuchsia_async_track_table()->Insert(row);
  fuchsia_async_tracks_[tuple] = id;
  return id;
}

TrackId TrackTracker::InternGpuTrack(const tables::GpuTrackTable::Row& row) {
  GpuTrackTuple tuple{row.name.id, row.scope, row.context_id.value_or(0)};

  auto it = gpu_tracks_.find(tuple);
  if (it != gpu_tracks_.end())
    return it->second;

  auto id = context_->storage->mutable_gpu_track_table()->Insert(row);
  gpu_tracks_[tuple] = id;
  return id;
}

TrackId TrackTracker::InternChromeAsyncTrack(
    const tables::ChromeAsyncTrackTable::Row& row,
    StringId source_scope) {
  ChromeTrackTuple tuple;

  if (row.upid.has_value()) {
    tuple.scope = ChromeTrackTuple::Scope::kProcess;
    tuple.upid = row.upid;
  } else {
    tuple.scope = ChromeTrackTuple::Scope::kGlobal;
  }

  tuple.source_id = row.async_id;
  tuple.source_scope = source_scope;

  auto it = chrome_tracks_.find(tuple);
  if (it != chrome_tracks_.end())
    return it->second;

  auto id = context_->storage->mutable_chrome_async_track_table()->Insert(row);
  chrome_tracks_[tuple] = id;
  return id;
}

TrackId TrackTracker::UpdateDescriptorTrack(uint64_t uuid,
                                            StringId name,
                                            base::Optional<UniquePid> upid,
                                            base::Optional<UniqueTid> utid) {
  DescriptorTrackTuple tuple{static_cast<int64_t>(uuid)};

  auto it = descriptor_tracks_.find(tuple);
  if (it != descriptor_tracks_.end()) {
    // Update existing track for |uuid|.
    TrackId track_id = it->second;
    context_->storage->mutable_track_table()->mutable_name()->Set(track_id,
                                                                  name);

#if PERFETTO_DLOG_IS_ON()
    if (upid) {
      // Verify that upid didn't change.
      auto scoped_track_row =
          context_->storage->chrome_scoped_track_table().id().IndexOf(
              SqlValue::Long(track_id));
      if (!scoped_track_row) {
        PERFETTO_DLOG("Can't update non-scoped track with uuid %" PRIu64
                      " to a scoped track.",
                      uuid);
      } else {
        auto old_upid = context_->storage->chrome_scoped_track_table()
                            .upid()[*scoped_track_row];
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
        descriptor_tracks_[tuple] = track_id;
        return track_id;
      }
    }

    // New thread track.
    tables::ThreadTrackTable::Row row(name, static_cast<int64_t>(uuid), utid);
    TrackId track_id =
        context_->storage->mutable_thread_track_table()->Insert(row);
    descriptor_tracks_[tuple] = track_id;
    if (descriptor_tracks_by_utid_.find(*utid) ==
        descriptor_tracks_by_utid_.end()) {
      descriptor_tracks_by_utid_[*utid] = track_id;
    }
    return track_id;
  }

  // New async track.
  tables::ChromeAsyncTrackTable::Row row(name, static_cast<int64_t>(uuid),
                                         upid);
  TrackId track_id =
      context_->storage->mutable_chrome_async_track_table()->Insert(row);
  descriptor_tracks_[tuple] = track_id;
  return track_id;
}

base::Optional<TrackId> TrackTracker::GetDescriptorTrack(uint64_t uuid) const {
  DescriptorTrackTuple tuple{static_cast<int64_t>(uuid)};

  auto it = descriptor_tracks_.find(tuple);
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

  DescriptorTrackTuple tuple{static_cast<int64_t>(kDefaultDescriptorTrackUuid)};

  tables::TrackTable::Row row(default_descriptor_track_name_id_,
                              kDefaultDescriptorTrackUuid);
  TrackId track_id = context_->storage->mutable_track_table()->Insert(row);
  descriptor_tracks_[tuple] = track_id;
  return track_id;
}

}  // namespace trace_processor
}  // namespace perfetto
