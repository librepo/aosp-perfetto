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

#ifndef SRC_TRACE_PROCESSOR_TRACK_TRACKER_H_
#define SRC_TRACE_PROCESSOR_TRACK_TRACKER_H_

#include "src/trace_processor/trace_processor_context.h"
#include "src/trace_processor/trace_storage.h"

namespace perfetto {
namespace trace_processor {

// Tracks and stores tracks based on track types, ids and scopes.
class TrackTracker {
 public:
  explicit TrackTracker(TraceProcessorContext*);

  // Interns a given async track into the storage by returning the track id if
  // the track already exists in the storage (the criteria on which existence is
  // checked is below) or inserting and returning the newly returned track id.
  //
  // Existence is checked based on several properties of the async track row:
  // 1. The type of the track (as given by row.type())
  // 2. The scope of the track (computed from checking which one of the set
  // {upid} is non-null null or global otherwise)
  // 3. The scoped id of the track (e.g. if the scope is process, given by
  // row.upid)
  // 4. The async id of the track (as given by row.chrome_async_id,
  // row.fuchsia_correlation_id, ...)
  //
  // For Chrome legacy tracks, there is one further property:
  // 5. The source scope of the id of the track.
  // Note: all other users should not pass an argument for |source_scope| and
  // should use the default.
  TrackId InternAsyncTrack(const tables::AsyncTrackTable::Row& row,
                           StringId source_scope = kNullStringId);

  // Create or update the track for the TrackDescriptor with the given |uuid|.
  // Optionally, associate the track with a process or thread.
  TrackId UpdateDescriptorTrack(uint64_t uuid,
                                StringId name,
                                base::Optional<UniquePid> upid,
                                base::Optional<UniqueTid> utid);

  // Returns the ID of the track for the TrackDescriptor with the given |uuid|.
  // Returns nullopt if no TrackDescriptor with this |uuid| has been parsed yet.
  base::Optional<TrackId> GetDescriptorTrack(uint64_t uuid) const;

  // Returns the ID of the TrackDescriptor track associated with the given utid.
  // If the trace contained multiple tracks associated with the utid, the first
  // created track is returned. Creates a new track if no such track exists.
  TrackId GetOrCreateDescriptorTrackForThread(UniqueTid utid);

  // Returns the ID of the implicit trace-global default TrackDescriptor track.
  TrackId GetOrCreateDefaultDescriptorTrack();

 private:
  struct TrackScopeTuple {
    // The type of the track.
    NullTermStringView type;

    // The id of the track in the source of events (i.e. the trace itself). This
    // can be the async id for async tracks, utid for thread tracks etc.
    int64_t source_id;

    // The scope of the track and the id in the scope (if it exists).
    NullTermStringView scope;
    base::Optional<int64_t> scope_id;

    // This field are only filled for Chrome legacy tracks and should not be
    // used by new users.
    StringId source_scope;

    friend bool operator<(const TrackScopeTuple& l, const TrackScopeTuple& r) {
      return std::tie(l.type, l.source_id, l.scope, l.scope_id,
                      l.source_scope) <
             std::tie(r.type, r.source_id, r.scope, r.scope_id, r.source_scope);
    }
  };

  static constexpr TrackId kDefaultDescriptorTrackUuid = 0u;

  std::map<TrackScopeTuple, TrackId> tracks_;
  std::map<UniqueTid, TrackId> descriptor_tracks_by_utid_;

  TraceProcessorContext* const context_;
  StringId default_descriptor_track_name_id_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACK_TRACKER_H_
