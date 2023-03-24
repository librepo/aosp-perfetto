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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CLOCK_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CLOCK_TRACKER_H_

#include <stdint.h>

#include <array>
#include <cinttypes>
#include <map>
#include <random>
#include <set>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

class ClockTrackerTest;
class TraceProcessorContext;

class ClockTracker {
 public:
  using ClockId = uint64_t;
  using Timestamp = int64_t;

  explicit ClockTracker(TraceStorage*);
  virtual ~ClockTracker();

  // Clock description.
  struct Clock {
    explicit Clock(ClockId clock_id) : id(clock_id) {}
    Clock(ClockId clock_id, int64_t unit, bool incremental)
        : id(clock_id), unit_multiplier_ns(unit), is_incremental(incremental) {}

    ClockId id;
    int64_t unit_multiplier_ns = 1;
    bool is_incremental = false;
  };

  // Timestamp with clock.
  struct ClockTimestamp {
    ClockTimestamp(ClockId id, Timestamp ts) : clock(id), timestamp(ts) {}
    ClockTimestamp(ClockId id, Timestamp ts, int64_t unit, bool incremental)
        : clock(id, unit, incremental), timestamp(ts) {}

    Clock clock;
    Timestamp timestamp;
  };

  using Snapshot = const std::vector<ClockTimestamp>&;

  void AddSnapshot(Snapshot);

  base::StatusOr<Timestamp> ToTraceTime(ClockId, Timestamp);

  void SetTraceTimeClock(ClockId clock_id) {
    PERFETTO_DCHECK(!IsSequenceClock(clock_id));
    if (trace_time_clock_id_used_for_conversion_ &&
        trace_time_clock_id_ != clock_id) {
      PERFETTO_ELOG("Not updating trace time clock from %" PRIu64 " to %" PRIu64
                    " because the old clock was already used for timestamp "
                    "conversion - ClockSnapshot too late in trace?",
                    trace_time_clock_id_, clock_id);
      return;
    }
    trace_time_clock_id_ = clock_id;
  }

  // IDs in the range [64, 128) are reserved for sequence-scoped clock ids.
  // They can't be passed directly in ClockTracker calls and must be resolved
  // to 64-bit global clock ids by calling SeqScopedClockIdToGlobal().
  static bool IsSequenceClock(ClockId clock_id) {
    return clock_id >= 64 && clock_id < 128;
  }

  // Converts a sequence-scoped clock ids to a global clock id that can be
  // passed as argument to ClockTracker functions.
  static ClockId SeqenceToGlobalClock(uint32_t seq_id, ClockId clock_id) {
    PERFETTO_DCHECK(IsSequenceClock(clock_id));
    return (static_cast<uint64_t>(seq_id) << 32) | clock_id;
  }

 private:
  // TODO(b/273263113): Remove in the next stages.
  friend class ClockTrackerTest;

  struct SubSnapshot {
    Timestamp src_ts;
    Timestamp target_ts;

    bool operator<(Timestamp value) { return src_ts < value; }
    bool operator<=(Timestamp value) { return src_ts <= value; }
    bool operator>(Timestamp value) { return src_ts > value; }
    bool operator>=(Timestamp value) { return src_ts >= value; }
    bool operator==(Timestamp value) { return src_ts == value; }
    bool operator!=(Timestamp value) { return src_ts != value; }
  };

  using Timeline = std::vector<SubSnapshot>;
  using ClockToTimeline = base::FlatHashMap<ClockId, Timeline>;

  ClockTracker(const ClockTracker&) = delete;
  ClockTracker& operator=(const ClockTracker&) = delete;

  // Returns whether |global_clock_id| represents a sequence-scoped clock, i.e.
  // a ClockId returned by SeqScopedClockIdToGlobal().
  static bool IsConvertedSequenceClock(ClockId global_clock_id) {
    // If the id is > 2**32, this is a sequence-scoped clock id translated into
    // the global namespace.
    return (global_clock_id >> 32) > 0;
  }

  base::Optional<ClockTimestamp> IsTraceTimeClockInSnapshot(Snapshot snapshot) {
    for (const auto clock_timestamp : snapshot) {
      if (clock_timestamp.clock.id == trace_time_clock_id_)
        return clock_timestamp;
    }
    return base::nullopt;
  }

  bool IsSnapshotUnjoined(Snapshot snapshot) {
    for (const auto clock_timestamp : snapshot) {
      if (joined_graph_.Find(clock_timestamp.clock.id))
        return false;
    }
    return true;
  }

  void MergeUnjoinedGraph(ClockId clock_id, SubSnapshot clock_to_tt) {
    if (unjoined_graphs_.empty()) {
      joined_graph_.Insert(clock_id, {clock_to_tt});
      return;
    }

    base::FlatHashMap<ClockId, ClockToTimeline>* graph_with_clock = nullptr;

    for (auto& graph : unjoined_graphs_) {
      if (graph.Find(clock_id))
        graph_with_clock = &graph;
    }

    if (!graph_with_clock) {
      joined_graph_.Insert(clock_id, {clock_to_tt});
      return;
    }
  }

  void UpdateUnjoinedGraphs(Snapshot snapshot);

  void UpdateSnapshotClocksWithTraceTime(Snapshot, Timestamp trace_time_ts);

  void UpdateJoinedGraph(Timestamp trace_time_ts);

  Timestamp MaxTraceTimeFromSnapshot(Snapshot snapshot) {
    Timestamp max_ts = -1;
    for (const auto clock_timestamp : snapshot) {
      auto timeline = joined_graph_.Find(clock_timestamp.clock.id);
      Timestamp ts = clock_timestamp.timestamp;
      if (timeline->back().target_ts < ts) {
        SubSnapshot last_clock_time = timeline->back();
        int64_t offset = ts - last_clock_time.target_ts;
        max_ts = std::max({last_clock_time.src_ts + offset, max_ts});
        continue;
      }

      // If it is not the last value then look for a lower bound of the value.
      auto lower_bound =
          std::lower_bound(timeline->begin(), timeline->end(), ts,
                           [](const SubSnapshot& time, Timestamp val) {
                             return time.target_ts < val;
                           });
      int64_t offset = ts - lower_bound->target_ts;
      max_ts = std::max({lower_bound->src_ts + offset, max_ts});
    }
    return max_ts;
  }

  TraceStorage* const storage_;
  ClockId trace_time_clock_id_ = 0;

  // There can be multiple unjoined graphs, each one stores all Timelines for
  // all other clocks in the graph.
  std::vector<base::FlatHashMap<ClockId, ClockToTimeline>> unjoined_graphs_;

  // Trivial spanning tree, with trace time clock in the center and all clocks
  // connected to it. No other edges.
  ClockToTimeline joined_graph_;

  bool trace_time_clock_id_used_for_conversion_ = false;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CLOCK_TRACKER_H_
