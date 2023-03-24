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

#include "src/trace_processor/importers/common/clock_tracker.h"

#include <time.h>

#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <queue>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/hash.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"

namespace perfetto {
namespace trace_processor {

using Clock = protos::pbzero::ClockSnapshot::Clock;

ClockTracker::ClockTracker(TraceStorage* storage)
    : storage_(storage),
      trace_time_clock_id_(protos::pbzero::BUILTIN_CLOCK_BOOTTIME) {}

ClockTracker::~ClockTracker() = default;

void ClockTracker::UpdateSnapshotClocksWithTraceTime(Snapshot snapshot,
                                                     Timestamp trace_time_ts) {
  for (const auto clock_timestamp : snapshot) {
    ClockId clock_id = clock_timestamp.clock.id;
    // Don't update the TraceTime clock.
    if (clock_id == trace_time_clock_id_)
      continue;

    Timeline* clock_timeline = joined_graph_.Find(clock_id);
    // If clock is not in joined_graph it will be in unmerged graph, which can
    // now be merged over the SubSnapshot with TraceTime.
    if (!clock_timeline) {
      MergeUnjoinedGraph(clock_id, {clock_timestamp.timestamp, trace_time_ts});
      continue;
    }

    // If this is the last element then we don't need to sort.
    if (clock_timeline->back() < trace_time_ts) {
      clock_timeline->push_back({clock_timestamp.timestamp, trace_time_ts});
      continue;
    }
    clock_timeline->push_back({clock_timestamp.timestamp, trace_time_ts});
    std::sort(clock_timeline->begin(), clock_timeline->end());
  }
}

void ClockTracker::UpdateJoinedGraph(Timestamp trace_time_ts) {
  for (auto clock_it = joined_graph_.GetIterator(); clock_it; ++clock_it) {
    Timeline& timeline = clock_it.value();
    // Check if this the highest yet seen TraceTime timestamp.
    if (timeline.back().src_ts < trace_time_ts) {
      SubSnapshot last_clock_time = timeline.back();
      int64_t offset = trace_time_ts - last_clock_time.src_ts;
      timeline.push_back({trace_time_ts, last_clock_time.target_ts + offset});
      return;
    }

    // If it is not the last value then look for a lower bound of the value
    // and add it. Keep timeline sorted.
    auto lower_bound =
        std::lower_bound(timeline.begin(), timeline.end(), trace_time_ts);
    int64_t offset = trace_time_ts - lower_bound->src_ts;
    timeline.push_back({trace_time_ts, lower_bound->src_ts + offset});
    std::sort(timeline.begin(), timeline.end());
  }
}

void ClockTracker::AddSnapshot(Snapshot snapshot) {
  base::Optional<ClockTimestamp> trace_time_clock_ts =
      IsTraceTimeClockInSnapshot(snapshot);

  // Unlikely to happen: if none of the clocks in the graph are joined, then we
  // have to fallback on updating values for unjoined graph. As long as a clock
  // is unjoined, all of the packets with this clock are discarded.
  if (!trace_time_clock_ts && IsSnapshotUnjoined(snapshot)) {
    UpdateUnjoinedGraphs(snapshot);
    return;
  }

  Timestamp trace_time_ts;
  if (trace_time_clock_ts) {
    trace_time_ts = trace_time_clock_ts->timestamp;
    // If snapshot contains TraceTimeClock we have real value to update other
    // snapshot clocks with.
    // - For MONO, we are also trying to check for suspend and, if found, add an
    // additional value for the beginning of suspend with the same MONO clock
    // time.
    // - If one of the clocks is unjoined, we join its whole graph now and
    // calculate a TraceTime value for each one of its snapshots.
    // Complexity: For each clock in the snapshot apart from TraceTime clock
    // a) find a key in the map
    // b) update a sorted vector and keep sorted state. Usually we add the last
    // value so it's free. If it is not last, we push back and sort.
    UpdateSnapshotClocksWithTraceTime(snapshot, trace_time_ts);
  } else {
    // To update the joined graph we fetch the maximum TraceTime value for each
    // of the snapshot clocks.
    // Complexity:
    // a) For each clock in the snapshot:
    //   i) Find the closest SubSnapshot for the Fetch the closest TraceTime to
    //   the ClockTime value from sorted vector.
    //   j) Get the TraceTime by offseting found TraceTime.
    // b) Calculate the max of all found snapshots.
    trace_time_ts = MaxTraceTimeFromSnapshot(snapshot);
  }
  // For each clock find the closest TraceTime value to `trace_time_ts` and
  // calculate a new pair to add based on the offset. In most situations it
  // should be trivial, as `trace_time_ts` will be greater equal the last seen
  // TraceTime value.
  // Complexity for each clock in joined graph:
  // a) Find the closest TraceTime to the `trace_time_ts` in sorted vector. If
  // `trace_time_ts` highest then previous max, this is trivial.
  // b) Update the timeline with SubSnapshot{(closest value on clock + offset),
  // `trace_time_ts`}.
  UpdateJoinedGraph(trace_time_ts);
}

}  // namespace trace_processor
}  // namespace perfetto
