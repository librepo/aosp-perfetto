/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TRACE_REDACTION_COMPONENTS_TIMELINE_TIMELINE_H_
#define SRC_TRACE_REDACTION_COMPONENTS_TIMELINE_TIMELINE_H_

#include <cstdint>
#include <map>
#include <optional>

#include "include/perfetto/ext/base/flat_hash_map.h"

namespace perfetto::trace_redaction {

class TimelineSpan {
 public:
  int32_t pid_ = 0;
  int32_t ppid_ = 0;

  // Only process tree processes will have an uid. This is the only way to
  // connect pids back to a package.
  std::optional<uint64_t> uid_;

  // Time values are non-trivial:
  //
  // The first span of pid = X will have an unbounded start time. All following
  // spans of pid = X will have an explicit (new task event) or derived start
  // time (process tree).
  //
  // The last span of pid = X will have an unbounded end time. All previous
  // spans of pid = X will have an explicit (process free) or derviced end time
  // (timestamp of curremt evemt).
  std::optional<uint64_t> start_;
  std::optional<uint64_t> end_;
};

class Timeline {
 public:
  /**
   * `packet_ts` is the TracePacket timestamp. This is a general timestamp that
   * can be used when there is no event ts and a timestamp is needed.
   *
   * `event_ts` is the event's timestamp. Event is a general terms, but can be
   * through as "high resolution timestamp". Not all events will have this (e.g.
   * ProcessTree_Processes or ProcessTree_Threads).
   */
  const TimelineSpan* Open(int32_t pid,
                           int32_t ppid,
                           std::optional<int32_t> uid,
                           uint64_t packet_ts,
                           std::optional<uint64_t> event_ts);

  /**
   * Set's a pid's end time and moves it from the cache to storage.
   */
  const TimelineSpan* Close(uint64_t now, int32_t pid);

  /**
   * Evacuates all `pids` from the cache and move them to storage. All pids are
   * saved with no end-time.
   */
  void Flush();

  /**
   * Returns process information for `pid` at a specific point in time. If there
   * is no processes running under `pid` at that time, returns `nullopt`.
   */
  [[nodiscard]] std::optional<TimelineSpan> QueryPid(uint64_t now,
                                                     int32_t pid) const;

 private:
  // Set the end time of the span and move it from cache to storage. This is
  // marked as "unsafe" because it assumes calling code has handled all
  // validation.
  const TimelineSpan* CloseUnsafe(int32_t pid, uint64_t now);

  base::FlatHashMap<int32_t, TimelineSpan> cache_;

  // Spans grouped by pid. Most groups will have size = 1. The only time a
  // key will have multiple values, is when a pid was re-used.
  std::multimap<int32_t, TimelineSpan, std::greater<>> storage_;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_COMPONENTS_TIMELINE_TIMELINE_H_
