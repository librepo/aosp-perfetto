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

#include "src/trace_redaction/process_thread_timeline.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "perfetto/base/logging.h"

namespace perfetto::trace_redaction {
namespace {
// Limit the number of iterations to avoid an infinite loop. 10 is a generous
// number of iterations.
constexpr size_t kMaxSearchDepth = 10;

bool OrderEvent(const ProcessThreadTimeline::Event& left,
                const ProcessThreadTimeline::Event& right) {
  return left.pid < right.pid;
}

bool OrderOccupancy(const ProcessThreadTimeline::Occupancy& left,
                    const ProcessThreadTimeline::Occupancy& right) {
  return (left.pid == right.pid) ? (left.ts < right.ts)
                                 : (left.pid < right.pid);
}

bool SearchOccupancyByPid(const ProcessThreadTimeline::Occupancy& left,
                          const ProcessThreadTimeline::Occupancy& right) {
  return left.pid < right.pid;
}

bool SearchOccupancyByTs(const ProcessThreadTimeline::Occupancy& left,
                         const ProcessThreadTimeline::Occupancy& right) {
  return left.ts < right.ts;
}

}  // namespace

void ProcessThreadTimeline::Append(const Event& event) {
  events_.push_back(event);
  mode_ = Mode::kWrite;
}

void ProcessThreadTimeline::Annotate(const Occupancy& occupancy) {
  occupancy_.push_back(occupancy);
  mode_ = Mode::kWrite;
}

void ProcessThreadTimeline::Sort() {
  std::sort(events_.begin(), events_.end(), OrderEvent);
  std::sort(occupancy_.begin(), occupancy_.end(), OrderOccupancy);

  mode_ = Mode::kRead;
}

bool ProcessThreadTimeline::PidConnectsToUid(uint64_t ts,
                                             int32_t pid,
                                             uint64_t uid) const {
  PERFETTO_DCHECK(mode_ == Mode::kRead);

  auto event = FindPreviousEvent(ts, pid);

  for (size_t d = 0; d < kMaxSearchDepth; ++d) {
    // The thread/process was freed. It won't exist until a new open event.
    if (event.type != Event::Type::kOpen) {
      return false;
    }

    // TODO(vaage): Normalize the uid values.
    if (event.uid == uid) {
      return true;
    }

    // If there is no parent, there is no way to keep searching.
    if (event.ppid == Event::kUnknownPid) {
      return false;
    }

    event = FindPreviousEvent(ts, event.ppid);
  }

  return false;
}

ProcessThreadTimeline::Event ProcessThreadTimeline::FindPreviousEvent(
    uint64_t ts,
    int32_t pid) const {
  PERFETTO_DCHECK(mode_ == Mode::kRead);

  Event fake = Event::Close(ts, pid);

  // Events are sorted by pid, creating islands of data. This search is to put
  // the cursor at the start of pid's island. Each island will be small (a
  // couple of items), so searching within the islands should be cheap.
  auto at = std::lower_bound(events_.begin(), events_.end(), fake, OrderEvent);

  // `pid` was not found in `events_`.
  if (at == events_.end()) {
    return {};
  }

  // "no best option".
  Event best = {};

  // Run through all events (related to this pid) and find the last event that
  // comes before ts. If the events were in order by time, the search could be
  // more efficient, but the gains are margin because:
  //
  // 1. The number of edge cases go up.
  //
  // 2. The code is harder to read.
  //
  // 3. The performance gains are minimal or non-existant because of the small
  //    number of events.
  for (; at != events_.end() && at->pid == pid; ++at) {
    // This event is after "now" and can safely be ignored.
    if (at->ts > ts) {
      continue;
    }

    // `at` is know to be before now. So it is always safe to accept an event.
    //
    // All ts values are positive. However, ts_at and ts_best are both less than
    // ts (see early condition), meaning they can be considered negative values.
    //
    //      at        best            ts
    //   <---+-----------+-------------+---->
    //      31          64            93
    //
    //      at        best            ts
    //   <---+-----------+-------------+---->
    //     -62         -29             0
    //
    // This means that the latest ts value under ts is the closest to ts.

    if (best.type == Event::Type::kInvalid || at->ts > best.ts) {
      best = *at;
    }

    // This handles the rare edge case where an open and close event occur at
    // the same time. The close event must get priority. This is done by
    // allowing close events to use ">=" where as other events can only use ">".
    if (at->type == Event::Type::kClose && at->ts == best.ts) {
      best = *at;
    }
  }

  return best;
}

ProcessThreadTimeline::Occupancy ProcessThreadTimeline::FindOccupancy(
    uint64_t ts,
    int32_t pid) const {
  PERFETTO_DCHECK(mode_ == Mode::kRead);

  Occupancy fake = {ts, pid, Occupancy::kUnknownCpu};

  // If the process/thread is not active, then any annotations should be
  // ignored.
  if (FindPreviousEvent(ts, pid).type != Event::Type::kOpen) {
    return {ts, Occupancy::kUnknownPid, Occupancy::kUnknownCpu};
  }

  // bool(*iter < value) is false
  auto left = std::lower_bound(occupancy_.begin(), occupancy_.end(), fake,
                               SearchOccupancyByPid);

  // lower_boud() will return the first entry for pid P. If pid P has no
  // entries, lower_bound() will return end().
  if (left == occupancy_.end()) {
    return {ts, Occupancy::kUnknownPid, Occupancy::kUnknownCpu};
  }

  // upper_bound() will go past the last entry for pid P (it < upper_bound()).
  // If left was not end(), then right will always be valid.
  auto right = std::upper_bound(occupancy_.begin(), occupancy_.end(), fake,
                                SearchOccupancyByPid);

  // Now that we have left and bound, we can iterate through the range.
  // However, since all values for pid P are ordered by time, a time-based
  // search is possible.
  //
  // P       4    8    12    Q
  // | <-----|----|----|-----|---->
  //           |
  //           6?
  //
  //  1. Assume pid P has 3 entries: t=4, t=8, t=12.
  //  2. Assume that an incoming query is for t=6.
  //
  //  3. Assume that Ep(t)  = the entry for pid P at time T.
  //  4. Assume that Ep'(t) = the entry for pid P at or just before time T.
  //
  // Because T=8 has an actual value, the return values at time 8 should be:
  //
  //  Ep(8)  = Ep(8)
  //  Ep'(8) = Ep(8)
  //
  // But, because T=6 has no actual value, the return values at time 6 should
  // be:
  //
  //  Ep(6)  = undefined
  //  Ep'(6) = Ep(4)

  // To get the documented behaviour, it is easier to use upper_bound().
  // upper_bound() will always return one pass the target value. In the above
  // example:
  //
  //  1. upper_bound(left, right, 8) = 12
  //  2. upper_bound(left, right, 6) = 8
  //
  // This means the intended return value is one step back from the
  // upper_bound() returned value. The only edge case here is if left is for the
  // first pid and the series.
  auto at = std::upper_bound(left, right, fake, SearchOccupancyByTs);

  // Stepping back would cause 'at' to fall out of the left/right range.
  if (at == left) {
    return {ts, pid, Occupancy::kUnknownCpu};
  }

  auto found = *std::prev(at);
  found.ts = ts;

  return found;
}

}  // namespace perfetto::trace_redaction
