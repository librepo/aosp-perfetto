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

#include "src/trace_redaction/timeline.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace perfetto::trace_redaction {
namespace {

bool OrderByPid(const Timeline::Event& left, const Timeline::Event& right) {
  return left.pid < right.pid;
}

bool OrderEventByPidThenTime(const Timeline::Event& left,
                             const Timeline::Event& right) {
  return left.pid == right.pid ? left.ts < right.ts : left.pid < right.pid;
}

}  // namespace

void Timeline::AppendOpen(uint64_t ts,
                          uint64_t uid,
                          int32_t ppid,
                          int32_t pid) {
  Event event;
  event.type = Event::Type::kOpen;
  event.ts = ts;
  event.pid = pid;
  event.ppid = ppid;
  event.uid = uid;

  write_only_events_.push_back(event);
}

void Timeline::AppendOpen(uint64_t ts, int32_t ppid, int32_t pid) {
  Event event;
  event.type = Event::Type::kOpen;
  event.ts = ts;
  event.pid = pid;
  event.ppid = ppid;
  event.uid = 0;

  write_only_events_.push_back(event);
}

void Timeline::AppendClose(uint64_t ts, int32_t pid) {
  Event event;
  event.type = Event::Type::kClose;
  event.ts = ts;
  event.pid = pid;

  write_only_events_.push_back(event);
}

void Timeline::Seal() {
  // Sort by pid and then my time so that, given a pid, it is trivial to find an
  // event for a time.
  read_only_events_.reserve(write_only_events_.size());
  read_only_events_.assign(write_only_events_.begin(),
                           write_only_events_.end());
  std::sort(read_only_events_.begin(), read_only_events_.end(),
            OrderEventByPidThenTime);

  // Events have been moved from the write-only list to the read-only vector.
  // The resources backing the write-only list can be release.
  write_only_events_.clear();

  for (auto event : read_only_events_) {
    auto event_with_package = Search(0, event.ts, event.pid);

    if (event_with_package == read_only_events_.end()) {
      continue;
    }

    if (event_with_package->type == Event::Type::kInvalid) {
      continue;
    }

    if (event_with_package->uid == 0) {
      continue;
    }

    event.uid = event_with_package->uid;
  }
}

void Timeline::Reduce(uint64_t package_uid) {
  auto remove_open_events = [package_uid](const Event& event) {
    return event.uid != package_uid && event.type == Event::Type::kOpen;
  };

  read_only_events_.erase(
      std::remove_if(read_only_events_.begin(), read_only_events_.end(),
                     remove_open_events),
      read_only_events_.end());
}

Timeline::Slice Timeline::Search(uint64_t ts, int32_t pid) const {
  auto e = Search(0, ts, pid);

  Slice s;
  s.pid = pid;
  s.uid = 0;

  if (e != read_only_events_.end()) {
    s.uid = e->uid;
  }

  return s;
}

std::vector<Timeline::Event>::const_iterator
Timeline::Search(size_t depth, uint64_t ts, int32_t pid) const {
  // Limit the number of iterations to avoid an infinite loop. 10 is a generous
  // number of iterations.
  if (depth >= 10) {
    return read_only_events_.end();
  }

  auto event = FindPreviousEvent(ts, pid);

  // No more events.
  if (event == read_only_events_.end()) {
    return read_only_events_.end();
  }

  // The thread/process was freed. It won't exist until a new open event.
  if (event->type != Event::Type::kOpen) {
    return read_only_events_.end();
  }

  // Ran out of parents.
  if (event->ppid == 0) {
    return event;
  }

  // Found a package.
  if (event->uid != 0) {
    return event;
  }

  return Search(depth + 1, ts, event->ppid);
}

std::vector<Timeline::Event>::const_iterator Timeline::FindPreviousEvent(
    uint64_t ts,
    int32_t pid) const {
  Event fake;
  fake.ts = ts;
  fake.pid = pid;

  // Events are in ts-order within each pid-group. See Optimize(), Because each
  // group is small (the vast majority will have two events [start + event, no
  // reuse]).
  //
  // Find the first process event. Then perform a linear search. There won't be
  // many events per process.
  auto at = std::lower_bound(read_only_events_.begin(), read_only_events_.end(),
                             fake, OrderByPid);

  // `pid` was not found in `read_only_events_`.
  if (at == read_only_events_.end()) {
    return read_only_events_.end();
  }

  // Move past the previous event and then take a step back.
  while (at != read_only_events_.end() && at->pid == pid && at->ts <= ts) {
    ++at;
  }

  --at;

  if (at->pid != pid || at->ts > ts || at->type != Event::Type::kOpen) {
    return read_only_events_.end();
  }

  return at;
}

}  // namespace perfetto::trace_redaction
