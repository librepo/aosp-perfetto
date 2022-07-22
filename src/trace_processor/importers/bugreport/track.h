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

#pragma once

#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/event_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include <map>

namespace perfetto {
namespace trace_processor {

class StateTrack {
 public:
  using TrackSetId = uint32_t;

  StateTrack(TraceProcessorContext* context,
             TrackSetId track_set_id,
             int64_t cookie)
      : context_(context), track_set_id_(track_set_id), cookie_(cookie) {}

  void setState(int64_t ts, base::StringView state);
  void setState(int64_t ts,
                base::StringView state,
                EventTracker::SetArgsCallback args_callback);
  void clearState(int64_t ts);
  void createEvent(int64_t ts, base::StringView state);
  void createEvent(int64_t ts,
                   base::StringView state,
                   EventTracker::SetArgsCallback args_callback);

 private:
  TraceProcessorContext* context_;
  TrackSetId track_set_id_;
  int64_t cookie_;
};

class CounterTrack {
 public:
  using TrackId = tables::TrackTable::Id;

  CounterTrack(TraceProcessorContext* context, TrackId track_id)
      : context_(context), track_id_(track_id) {}

  void setValue(int64_t ts, double value);

 private:
  TraceProcessorContext* context_;
  TrackId track_id_;
};

}  // namespace trace_processor
}  // namespace perfetto
