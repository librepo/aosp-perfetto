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

#ifndef SRC_TRACE_PROCESSOR_TABLES_TRACK_TABLES_H_
#define SRC_TRACE_PROCESSOR_TABLES_TRACK_TABLES_H_

#include "src/trace_processor/string_pool.h"
#include "src/trace_processor/tables/macros.h"

namespace perfetto {
namespace trace_processor {
namespace tables {

#define PERFETTO_TP_TRACK_TABLE_DEF(NAME, PARENT, C) \
  NAME(TrackTable, "track")                          \
  PERFETTO_TP_ROOT_TABLE(PARENT, C)                  \
  C(StringPool::Id, name)

PERFETTO_TP_TABLE(PERFETTO_TP_TRACK_TABLE_DEF);

#define PERFETTO_TP_THREAD_TRACK_TABLE_DEF(NAME, PARENT, C) \
  NAME(ThreadTrackTable, "thread_track")                    \
  PARENT(PERFETTO_TP_TRACK_TABLE_DEF, C)                    \
  C(uint32_t, utid)

PERFETTO_TP_TABLE(PERFETTO_TP_THREAD_TRACK_TABLE_DEF);

// This table is not intended to be inserted directly into, be exposed
// to SQLite or to be used directly. Instead, it acts as a parent class
// for any track which has the notion of scoping.
// If adding a new scoped field here, make sure to update the logic in
// TrackTracker as well.
#define PERFETTO_TP_SCOPED_TRACK_TABLE_DEF(NAME, PARENT, C) \
  NAME(ScopedTrackTable, "scoped_track")                    \
  PARENT(PERFETTO_TP_TRACK_TABLE_DEF, C)                    \
  C(base::Optional<uint32_t>, upid)

PERFETTO_TP_TABLE(PERFETTO_TP_SCOPED_TRACK_TABLE_DEF);

#define PERFETTO_TP_CHROME_LEGACY_SYNC_TRACK_TABLE_DEF(NAME, PARENT, C) \
  NAME(ChromeLegacySyncTrackTable, "chrome_legacy_sync_track")          \
  PARENT(PERFETTO_TP_SCOPED_TRACK_TABLE_DEF, C)

PERFETTO_TP_TABLE(PERFETTO_TP_CHROME_LEGACY_SYNC_TRACK_TABLE_DEF);

#define PERFETTO_TP_ASYNC_TRACK_TABLE_DEF(NAME, PARENT, C) \
  NAME(AsyncTrackTable, "async_track")                     \
  PARENT(PERFETTO_TP_SCOPED_TRACK_TABLE_DEF, C)            \
  C(base::Optional<int64_t>, chrome_async_id)              \
  C(base::Optional<int64_t>, fuchsia_correlation_id)       \
  C(base::Optional<int32_t>, gpu_hwqueue_id)               \
  C(base::Optional<uint32_t>, graphics_frame_id)

PERFETTO_TP_TABLE(PERFETTO_TP_ASYNC_TRACK_TABLE_DEF);

#define PERFETTO_TP_GPU_TRACKS_DEF(NAME, PARENT, C) \
  NAME(GpuTrackTable, "gpu_track")                  \
  PERFETTO_TP_ROOT_TABLE(PARENT, C)                 \
  C(uint32_t, track_id)                             \
  C(StringPool::Id, scope)                          \
  C(base::Optional<int64_t>, context_id)

PERFETTO_TP_TABLE(PERFETTO_TP_GPU_TRACKS_DEF);

}  // namespace tables
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TABLES_TRACK_TABLES_H_
