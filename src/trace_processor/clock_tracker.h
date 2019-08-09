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

#ifndef SRC_TRACE_PROCESSOR_CLOCK_TRACKER_H_
#define SRC_TRACE_PROCESSOR_CLOCK_TRACKER_H_

#include <stdint.h>

#include <array>
#include <map>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

// TODO(primiano): we need to disambiguate sequence-scoped clock IDs.
// For clock IDs > 63 and < 128 the clock id should really become
// "sequence_id || clock_id".
using ClockId = uint32_t;

class ClockTracker {
 public:
  // Max number of recursion attempts when trying to resolve a clock.
  static constexpr size_t kRecursionLimit = 4;

  explicit ClockTracker(TraceProcessorContext*);
  virtual ~ClockTracker();

  // Starts a new snapshots. All Append() calls after this call will get the
  // same snapshot id.
  void NewSnapshot() { ++cur_snapshot_id_; }

  // Appends a new snapshot for the given clock domain. This must be called
  // after calling NewSnapshot().
  // This is typically called by the code that reads the ClockSnapshot packet.
  void Append(ClockId clock_id, int64_t timestamp_ns);

  // Converts the passed time in the given clock domain to the global trace
  // time (CLOCK_BOOTTIME for Android traces).
  base::Optional<int64_t> ToTraceTime(ClockId clock_id,
                                      int64_t ns,
                                      ClockId target_clock_id = 0) {
    target_clock_id = target_clock_id ? target_clock_id : trace_time_clock_id_;
    return ToTraceTimeRecursive(clock_id, target_clock_id, ns, 0, {});
  }

  int64_t GetFirstTimestamp(ClockId clock_id) const {
    auto it = clocks_.find(clock_id);
    if (it == clocks_.end() || it->second.empty()) {
      PERFETTO_DCHECK(false);
      return 0;
    }
    return it->second.front().timestamp_ns;
  }

 private:
  struct ClockSnapshot {
    uint32_t snapshot_id;
    int64_t timestamp_ns;
  };

  ClockTracker(const ClockTracker&) = delete;
  ClockTracker& operator=(const ClockTracker&) = delete;

  base::Optional<int64_t> ToTraceTimeRecursive(
      ClockId src_clock_id,
      ClockId target_clock_id,
      int64_t ns,
      size_t depth,
      std::array<ClockId, kRecursionLimit> clocks_seens);

  TraceProcessorContext* const context_;
  using ClockSnapshotVector = std::vector<ClockSnapshot>;
  std::map<ClockId, ClockSnapshotVector> clocks_;
  uint32_t cur_snapshot_id_ = 0;
  ClockId trace_time_clock_id_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOCK_TRACKER_H_
