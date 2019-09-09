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

// Associates tracks in the trace with their corresponding row in the |track|
// table.
class TrackTracker {
 public:
  explicit TrackTracker(TraceProcessorContext*);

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

  // Describes the ID of a legacy async event tracks in the source trace.
  struct SourceIdTuple {
    TrackScope scope;
    // Only relevant if scope is kProcess. Otherwise, should be set to 0.
    UniquePid upid;
    int64_t source_id;
    StringId source_id_scope;

    friend bool operator<(const SourceIdTuple& l, const SourceIdTuple& r) {
      return std::tie(l.scope, l.upid, l.source_id, l.source_id_scope) <
             std::tie(r.scope, r.upid, r.source_id, r.source_id_scope);
    }
  };

  // Returns the TrackId of the legacy async event track with the provided
  // |SourceIdTuple|. If no track for the provided ID tuple exists yet, creates
  // a new track for it and assigns the provided |name| to it. |name| is
  // ignored otherwise.
  TrackId GetOrCreateLegacyAsyncTrack(SourceIdTuple, StringId name);

 private:
  static constexpr TrackId kDefaultDescriptorTrackUuid = 0u;

  TraceProcessorContext* const context_;
  StringId default_descriptor_track_name_id_;

  std::map<SourceIdTuple, TrackId> legacy_async_tracks_;
  std::map<uint64_t, TrackId> descriptor_tracks_;
  std::map<UniqueTid, TrackId> descriptor_tracks_by_utid_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TRACK_TRACKER_H_
