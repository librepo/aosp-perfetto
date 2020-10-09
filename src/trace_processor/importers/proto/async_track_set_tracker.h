/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ASYNC_TRACK_SET_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ASYNC_TRACK_SET_TRACKER_H_

#include <unordered_map>

#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class AsyncTrackSetTracker {
 public:
  using TrackSetId = uint32_t;
  enum class NestingType {
    kUnnestable,
    kLegacySaturatingUnnestable,
  };

  explicit AsyncTrackSetTracker(TraceProcessorContext* context);
  ~AsyncTrackSetTracker() = default;

  TrackSetId InternAndroidSet(UniquePid, StringId name);

  TrackId Begin(TrackSetId id,
                int64_t cookie,
                NestingType = NestingType::kUnnestable);
  TrackId End(TrackSetId id, int64_t cookie);

 private:
  enum class TrackSetType {
    kAndroid,
  };
  struct TrackState {
    TrackId id;
    int64_t cookie;
    uint32_t nest_count;
  };
  struct AndroidTuple {
    UniquePid upid;
    StringId name;

    friend bool operator<(const AndroidTuple& l, const AndroidTuple& r) {
      return std::tie(l.upid, l.name) < std::tie(r.upid, r.name);
    }
  };
  struct TrackSet {
    TrackSetType type;
    union {
      // Only set when |type| == |TrackSetType::kAndroid|.
      AndroidTuple android_tuple;
    };
    std::vector<TrackState> tracks;
  };

  TrackState& GetOrCreateEmptyTrack(TrackSet& set, int64_t cookie);

  std::map<AndroidTuple, TrackSetId> android_track_set_ids_;
  std::vector<TrackSet> track_sets_;

  TraceProcessorContext* const context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ASYNC_TRACK_SET_TRACKER_H_
