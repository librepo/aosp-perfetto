/*
 * Copyright (C) 2022 The Android Open Source Project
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

#pragma once

#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/bugreport/track.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {


class TrackGroup {
 public:
  StateTrack CreateStateTrack(base::StringView name);
  CounterTrack CreateCounterTrack(base::StringView name);

  TrackGroup(TraceProcessorContext* context, UniquePid upid);
 private:

  TraceProcessorContext* context_;
  UniquePid upid_;
};

class TrackGroupTracker : Destructible {
 public:
  explicit TrackGroupTracker(TraceProcessorContext*);
  ~TrackGroupTracker() override;

  TrackGroup GetOrCreateTrackGroup(const std::string& name);

  static TrackGroupTracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->thread_state_tracker) {
      context->thread_state_tracker.reset(new TrackGroupTracker(context));
    }
    return static_cast<TrackGroupTracker*>(context->thread_state_tracker.get());
  }

 private:
  TraceProcessorContext* context_;
  std::map<std::string, TrackGroup> groups_;
};

}  // namespace trace_processor
}  // namespace perfetto
