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

  // Interns a given track into the storage by returning the track id if the
  // track already exists in the storage (the criteria on which existence is
  // checked is below) or inserting and returning the newly returned track id.
  //
  // Existence is checked based on several properties of the track row:
  // 1. The type of the track (as given by row.type())
  // 2. The scope of the track (as given by row.scope)
  // 3. The scoped id of the track (as given by one of row.upid,
  // row.async_track_id, ...)
  template <typename TrackSubclass>
  TrackId InternTrack(TrackSubclass* table,
                      const typename TrackSubclass::Row& row) {
    static_assert(std::is_base_of<typename TrackSubclass::Row,
                                  tables::TrackTable::Row>::value,
                  "Table parameter should be a subclass of TrackTable");
    return InternTrackScopeTuple(table, row, TrackScopeTuple(row));
  }

  // Interns the given Chrome legacy track into the tracks table.
  //
  // See InternTrack documentation for more details on this method.
  TrackId InternLegacyChromeAsyncTrack(tables::TrackTable* table,
                                       tables::TrackTable::Row row,
                                       StringId source_scope,
                                       int64_t source_scope_id) {
    return InternTrackScopeTuple(
        table, row, TrackScopeTuple(row, source_scope, source_scope_id));
  }

 private:
  struct TrackScopeTuple {
    NullTermStringView type;
    TrackScope scope;
    base::Optional<int64_t> scope_id;

    // These fields are only filled for Chrome legacy tracks and should not be
    // used by new users.
    StringId extra_scope;
    base::Optional<int64_t> extra_scope_id;

    TrackScopeTuple(tables::TrackTable::Row,
                    StringId extra_scope = kNullStringId,
                    base::Optional<int64_t> extra_scope_id = {});

    friend bool operator<(const TrackScopeTuple& l, const TrackScopeTuple& r) {
      return std::tie(l.type, l.scope, l.scope_id, l.extra_scope,
                      l.extra_scope_id) < std::tie(r.type, r.scope, r.scope_id,
                                                   r.extra_scope,
                                                   r.extra_scope_id);
    }
  };

  template <typename TrackSubclass>
  TrackId InternTrackScopeTuple(TrackSubclass* table,
                                const typename TrackSubclass::Row& row,
                                TrackScopeTuple tuple) {
    auto it = tracks_.find(tuple);
    if (it != tracks_.end())
      return it->second;

    auto id = table->Insert(row);
    tracks_[tuple] = id;
    return id;
  }

  std::map<TrackScopeTuple, TrackId> tracks_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACK_TRACKER_H_
