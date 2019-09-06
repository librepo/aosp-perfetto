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
  // 2. The id of the track (as given by one of row.upid, row.utid, ...)
  // 3. The scope of the track (as given by row.scope)
  //
  // Extra args:
  // In some rare cases, the trace itself contains the notion of a track with a
  // given id and scope. This method allows to pass these as extra_{id, scope}
  // to distinguish between where the track rows are identical but the trace
  // producer wanted them to be treated differently.
  template <typename TrackSubclass>
  TrackId InternTrack(TrackSubclass* table,
                      typename TrackSubclass::Row row,
                      base::Optional<int64_t> extra_id = {},
                      StringId extra_scope = {}) {
    static_assert(std::is_base_of<typename TrackSubclass::Row,
                                  tables::TrackTable::Row>::value,
                  "Table parameter should be a subclass of TrackTable");

    TrackScopeTuple scope(row, extra_id, extra_scope);
    auto it = tracks_.find(scope);
    if (it != tracks_.end())
      return it->second;

    auto id = table->Insert(row);
    tracks_[scope] = id;
    return id;
  }

 private:
  struct TrackScopeTuple {
    NullTermStringView type;
    base::Optional<int64_t> id;
    TrackScope scope;
    base::Optional<int64_t> extra_id;
    StringId extra_scope;

    TrackScopeTuple(tables::TrackTable::Row,
                    base::Optional<int64_t> extra_id,
                    StringId extra_id_scope);

    friend bool operator<(const TrackScopeTuple& l, const TrackScopeTuple& r) {
      return std::tie(l.type, l.id, l.scope, l.extra_id, l.extra_scope) <
             std::tie(r.type, r.id, r.scope, r.extra_id, r.extra_scope);
    }
  };
  std::map<TrackScopeTuple, TrackId> tracks_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACK_TRACKER_H_
