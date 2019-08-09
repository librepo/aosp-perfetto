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

#include "src/trace_processor/clock_tracker.h"

#include <inttypes.h>

#include <algorithm>

#include "perfetto/base/logging.h"
#include "src/trace_processor/trace_processor_context.h"
#include "src/trace_processor/trace_storage.h"

#include "perfetto/trace/clock_snapshot.pbzero.h"

namespace perfetto {
namespace trace_processor {

using Clock = protos::pbzero::ClockSnapshot::Clock;

ClockTracker::ClockTracker(TraceProcessorContext* ctx)
    : context_(ctx), trace_time_clock_id_(Clock::BOOTTIME) {}

ClockTracker::~ClockTracker() = default;

void ClockTracker::Append(ClockId clock_id, int64_t timestamp_ns) {
  ClockSnapshotVector& clock = clocks_[clock_id];
  if (!clock.empty()) {
    if (cur_snapshot_id_ <= clock.back().snapshot_id) {
      PERFETTO_ELOG(
          "Clock sync error: more than one value provided for clock id "
          "%" PRIu32 " for the same snapshot",
          clock_id);
      context_->storage->IncrementStats(stats::invalid_clock_snapshots);
      return;
    }
    if (timestamp_ns <= clock.back().timestamp_ns) {
      if (clock_id == Clock::MONOTONIC || clock_id == Clock::BOOTTIME) {
        PERFETTO_ELOG("Clock sync error: Builtin clock %" PRIu32
                      " moving backwards",
                      clock_id);
        context_->storage->IncrementStats(stats::invalid_clock_snapshots);
        return;
      }
      // This can happen in other clocks, for instance CLOCK_REALTIME if
      // adjusting the timezone or during daylight saving. In this case the most
      // reasonable thing we can do is obliterating all the past snapshots.
      while (!clock.empty() && clock.back().timestamp_ns >= timestamp_ns)
        clock.pop_back();
    }
  }
  clock.emplace_back(ClockSnapshot{cur_snapshot_id_, timestamp_ns});
}

base::Optional<int64_t> ClockTracker::ToTraceTimeRecursive(
    ClockId clock_id,
    ClockId target_clock_id,
    int64_t ns,
    size_t depth,
    std::array<ClockId, kRecursionLimit> clocks_visited) {
  // Sequence-scoped clocks are not supported yet.
  PERFETTO_DCHECK(clock_id <= Clock::BUILTIN_CLOCK_MAX_ID);

  PERFETTO_DLOG("%zu id=%u ns=%lld", depth, clock_id, ns);
  if (clock_id == target_clock_id)
    return ns;

  auto clock_it = clocks_.find(clock_id);
  const ClockSnapshotVector& clock = clock_it->second;
  if (clock_it == clocks_.end() || clock.empty() || depth == kRecursionLimit) {
    context_->storage->IncrementStats(stats::clock_sync_failure);
    return base::nullopt;
  }

  // First find the closest snapshot for the given timestamp in the current
  // clock domain.
  static auto comparator = [](int64_t lhs, const ClockSnapshot& rhs) {
    return lhs < rhs.timestamp_ns;
  };
  auto it = std::upper_bound(clock.begin(), clock.end(), ns, comparator);
  if (it != clock.cbegin())
    it--;
  const uint32_t snapshot_id = it->snapshot_id;

  // Now check if the same snapshot is present in another clock and if so
  // recurse into that.
  for (const auto& kv : clocks_) {
    const ClockId other_id = kv.first;
    const ClockSnapshotVector& other_clock = kv.second;
    PERFETTO_DLOG("  recursing into id=%u?", other_id);

    if (other_id == clock_id ||
        std::count(&clocks_visited[0], &clocks_visited[depth], other_id)) {
      continue;  // Don't recurse in already-visited clock domains.
    }

    // Find the clock snapshot in the |other_clock| having the same snapshot_id.
    static auto snapshot_id_comp = [](const ClockSnapshot& lhs,
                                      uint32_t rhs_snapshot_id) {
      return lhs.snapshot_id < rhs_snapshot_id;
    };

    PERFETTO_DLOG("  Search %u into %d", snapshot_id, other_id);
    auto snap_it = std::lower_bound(other_clock.cbegin(), other_clock.cend(),
                                    snapshot_id, snapshot_id_comp);
    if (snap_it == other_clock.cend() || snap_it->snapshot_id != snapshot_id) {
      continue;
    }

    int64_t relative_ts = (ns - it->timestamp_ns) + snap_it->timestamp_ns;
    PERFETTO_DLOG("  recursing into id=%u, rel %lld + %lld", other_id,
                  ns - it->timestamp_ns, snap_it->timestamp_ns);

    clocks_visited[depth] = clock_id;
    auto val = ToTraceTimeRecursive(other_id, target_clock_id, relative_ts,
                                    depth + 1, clocks_visited);
    if (val.has_value())
      return val;
  }

  context_->storage->IncrementStats(stats::clock_sync_failure);
  return base::nullopt;
}

}  // namespace trace_processor
}  // namespace perfetto
