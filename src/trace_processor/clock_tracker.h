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
#include <set>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class ClockTracker {
 public:
  // TODO(primiano): we need to disambiguate sequence-scoped clock IDs.
  // For clock IDs > 63 and < 128 the clock id should really become
  // "(sequence_id << 32) || clock_id".
  using ClockId = uint32_t;
  using SnapshotHash = uint32_t;

  using ClockGraphEdge = std::tuple<ClockId, ClockId, SnapshotHash>;

  struct ClockPath {
    static constexpr size_t kMaxLen = 4;
    ClockPath() = default;
    ClockPath(const ClockPath&) = default;

    explicit ClockPath(ClockId clock_id) : last(clock_id) {}

    ClockPath(const ClockPath& other, ClockId clock_id, SnapshotHash hash) {
      PERFETTO_DCHECK(other.len < kMaxLen);
      path = other.path;
      len = other.len + 1;
      last = clock_id;
      path[other.len] = ClockGraphEdge{other.last, clock_id, hash};
    }

    bool valid() const { return len > 0; }
    const ClockGraphEdge& at(uint32_t i) const { return path[i]; }

    uint32_t len = 0;
    ClockId last = 0;
    std::array<ClockGraphEdge, kMaxLen> path;
  };

  explicit ClockTracker(TraceProcessorContext*);
  virtual ~ClockTracker();

  // Appends a new snapshot for the given clock domains.
  // This is typically called by the code that reads the ClockSnapshot packet.
  void AddSnapshot(const std::map<ClockId, int64_t>&);

  ClockPath FindPath(ClockId, ClockId);

  // Appends a new snapshot for the given clock domain. This must be called
  // after calling NewSnapshot().
  // This is typically called by the code that reads the ClockSnapshot packet.
  void Append(ClockId clock_id, int64_t timestamp);

  base::Optional<int64_t> Convert(ClockId src_clock_id,
                                  int64_t src_timestamp,
                                  ClockId target_clock_id);

  base::Optional<int64_t> ToTraceTime(ClockId src_clock_id,
                                      int64_t src_timestamp) {
    return Convert(src_clock_id, src_timestamp, trace_time_clock_id_);
  }

  // int64_t GetFirstTimestamp(ClockId clock_id) const {
  //   auto it = clocks_.find(clock_id);
  //   if (it == clocks_.end() || it->second.snapshots.empty()) {
  //     PERFETTO_DCHECK(false);
  //     return 0;
  //   }
  //   return it->second.snapshots.front().timestamp_ns;
  // }

 private:
  struct ClockSnapshots {
    // Invariant: both vectors have the same cardinality.
    std::vector<uint32_t> snapshot_ids;
    std::vector<int64_t> timestamps_ns;
  };

  struct ClockDomain {
    // Snapshots are kept separate by their hash.
    std::map<SnapshotHash, ClockSnapshots> snapshots;

    // TODO(primiano): support other resolutions.
    int64_t ToNs(int64_t timestamp) const { return timestamp * resolution_ns; }

    const ClockSnapshots& GetSnapshot(uint32_t hash) const {
      auto it = snapshots.find(hash);
      PERFETTO_DCHECK(it != snapshots.end());
      return it->second;
    }

    int64_t resolution_ns = 1;
  };

  ClockTracker(const ClockTracker&) = delete;
  ClockTracker& operator=(const ClockTracker&) = delete;

  const ClockDomain& GetClock(ClockId clock_id) const {
    auto it = clocks_.find(clock_id);
    PERFETTO_DCHECK(it != clocks_.end());
    return it->second;
  }

  TraceProcessorContext* const context_;
  std::map<ClockId, ClockDomain> clocks_;
  std::set<ClockGraphEdge> clock_graph_;
  std::set<ClockId> non_monotonic_clocks_;
  uint32_t cur_snapshot_id_ = 0;
  ClockId trace_time_clock_id_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOCK_TRACKER_H_
