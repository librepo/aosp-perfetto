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

#ifndef SRC_TRACE_PROCESSOR_GPU_TRACK_TRACKER_H_
#define SRC_TRACE_PROCESSOR_GPU_TRACK_TRACKER_H_

#include <iostream>
#include "perfetto/protozero/field.h"
#include "src/trace_processor/trace_processor_context.h"
#include "src/trace_processor/trace_storage.h"

namespace perfetto {
namespace trace_processor {

// Tracks and stores GPU tracks by their source IDs.
class GpuTrackTracker {
 public:
  explicit GpuTrackTracker(TraceProcessorContext*);

  struct SourceIdTuple {
    StringId scope;
    StringId name;
    int64_t context;

    friend bool operator<(const SourceIdTuple& l, const SourceIdTuple& r) {
      return std::tie(l.scope, l.name, l.context) <
             std::tie(r.scope, r.name, r.context);
    }
  };

  // Returns the TrackId of the GPU track with the provided |SourceIdTuple|.
  // If no GPU track for the provided ID tuple exists yet, creates a new
  // GPU track and assigns the |id_tuple.name| to it.
  TrackId GetOrCreateTrack(SourceIdTuple id_tuple);

 private:
  std::map<SourceIdTuple, TrackId> tracks_;
  TraceProcessorContext* const context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_GPU_TRACK_TRACKER_H_
