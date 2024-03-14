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

#ifndef SRC_TRACE_REDACTION_TIMELINE_H_
#define SRC_TRACE_REDACTION_TIMELINE_H_

#include <cstdint>
#include <list>
#include <optional>
#include <vector>

namespace perfetto::trace_redaction {

// TODO(vaage): Write documentation.

class Timeline {
 public:
  // Marks the opening or closing of spans on the timeline.
  struct Event {
   public:
    enum class Type { kInvalid, kOpen, kClose };

    Type type = Type::kInvalid;

    // Valid: open & close
    uint64_t ts = 0;

    // Valid: open & close
    int32_t pid = -1;

    // Valid: open
    int32_t ppid = -1;

    // Valid: open
    uint64_t uid = 0;
  };

  // The state of a process at a specific point in time.
  struct Slice {
    int32_t pid = -1;

    // It is safe to use 0 as the invalid value because that's effectively
    // what happening in the trace.
    uint64_t uid = 0;
  };

  Timeline() = default;

  Timeline(const Timeline&) = delete;
  Timeline& operator=(const Timeline&) = delete;
  Timeline(Timeline&&) = delete;
  Timeline& operator=(Timeline&&) = delete;

  // Adds an "open" event for pid at ts with package uid.
  void AppendOpen(uint64_t ts, uint64_t uid, int32_t ppid, int32_t pid);

  // Adds an "open" event for pid at ts.
  void AppendOpen(uint64_t ts, int32_t ppid, int32_t pid);

  // Adds a "close" event for pid at ts.
  void AppendClose(uint64_t ts, int32_t pid);

  // Changes the timeline from write-only to read-only. Reading before calling
  // Seal() has undefined behaviour. Calling Append* after Seal() has undefined
  // behaviour.
  void Seal();

  // Removes events from the timeline that:
  //
  //  1. Reduces the number of events in the timeline to shrink the search
  //  space.
  //
  //  2. Does not invalidate the timeline.
  //
  // This can only be called after calling Seal(). Calling Reduce() before
  // Seal() has undefined behaviour. Calling Reduce() after AppendOpen() if
  // AppendClose() (without a call to Seal() call) has undefined behaviour.
  void Reduce(uint64_t package_uid);

  // Returns a snapshot that contains a process's pid and ppid, but contains the
  // first uid found in its parent-child chain. If a uid cannot be found, uid=0
  // is returned.
  //
  // `Seal()` must be called before this.
  Slice Search(uint64_t ts, int32_t pid) const;

 private:
  // Effectively this is the same as:
  //
  //  events_for(pid).before(ts).sort_by_time().last()
  std::vector<Event>::const_iterator FindPreviousEvent(uint64_t ts,
                                                       int32_t pid) const;

  std::vector<Event>::const_iterator Search(size_t depth,
                                            uint64_t ts,
                                            int32_t pid) const;

  // The number of events are unclear. Use a list when in "write-only" mode and
  // then change to a vector for "read-only" mode.
  std::list<Event> write_only_events_;
  std::vector<Event> read_only_events_;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_TIMELINE_H_
