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

TrackTracker::TrackTracker(TraceProcessorContext*) {}

TrackTracker::TrackScopeTuple::TrackScopeTuple(
    tables::TrackTable::Row row,
    StringId e_scope,
    base::Optional<int64_t> e_scope_id)
    : type(row.type()),
      scope(row.scope),
      extra_scope(e_scope),
      extra_scope_id(e_scope_id) {
  switch (row.scope) {
    case TrackScope::kGlobal:
      scope_id = row.global_id.value();
      break;
    case TrackScope::kProcess:
      scope_id = row.upid.value();
      break;
  }
}

}  // namespace trace_processor
}  // namespace perfetto
