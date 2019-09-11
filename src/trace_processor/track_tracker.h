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
//
// Existence of tracks in the class is checked based on several properties of
// the track row:
// 1. The type of the track (as given by row.type())
// 2. The id of the track - this varies depending on the subclass of the track
// table (for async tracks: row.chrome_async_id, ..., for thread tracks:
// row.utid etc.)
//
// Subclasses may specify other properties which are form part of the criteria
// for existence - see indvidiual method documentation for details on these.
class TrackTracker {
 public:
  explicit TrackTracker(TraceProcessorContext*);
  virtual ~TrackTracker();

  // Interns a given thread track into the storage by returning the track id if
  // the track already exists in the storage or inserting and returning the
  // newly returned track id.
  //
  // See the class documentation for the critera on which existence is checked.
  // For thread tracks, the id of the track is considered to be row.utid.
  //
  // Virtual for testing.
  virtual TrackId InternThreadTrack(const tables::ThreadTrackTable::Row& row);

  // Interns a given async track into the storage by returning the track id if
  // the track already exists in the storage or inserting and returning the
  // newly returned track id.
  //
  // See the class documentation for the critera on which existence is checked.
  // For async tracks, the id of the track is considered to be one of
  // {row.chrome_async_id, row.fuchsia_correlation_id, ...}.
  //
  // For async tracks there are two additional properties for existence:
  // 1. The scope of the track (computed from checking which one of the set
  // {upid} is non-null or global otherwise
  // 2. The scoped id of the track (e.g. if the scope is process, given by
  // row.upid)
  //
  // For Chrome legacy tracks, there is one further property:
  // 3. The source scope of the id of the track.
  // Note: all other users should not pass an argument for |source_scope| and
  // should use the default.
  //
  // Virtual for testing.
  virtual TrackId InternAsyncTrack(const tables::AsyncTrackTable::Row& row,
                                   StringId source_scope = kNullStringId);

  // Interns a given legacy Chrome scoped track into the storage by returning
  // the track id if the track already exists in the storage or inserting and
  // returning the newly returned track id.
  //
  // This method should only be used by Chrome legacy sync events; other callers
  // should either use InternAsyncTrack or create their own ScopedEvent subclass
  // and add a method to intern that.
  //
  // See the class documentation for the critera on which existence is checked.
  // For scoped tracks, the id of the track is always 0.
  //
  // For scoped tracks there are two additional properties for existence:
  // 1. The scope of the track (computed from checking which one of the set
  // {upid} is non-null or global otherwise
  // 2. The scoped id of the track (e.g. if the scope is process, given by
  // row.upid)
  //
  // Virtual for testing.
  virtual TrackId InternLegacyChromeScopedTrack(
      const tables::ScopedTrackTable::Row& row);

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

  std::map<TrackScopeTuple, TrackId> tracks_;
  TraceProcessorContext* const context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACK_TRACKER_H_
