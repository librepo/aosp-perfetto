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

#include "timeline.h"

#include <cstdint>
#include <map>
#include <optional>

namespace perfetto::trace_redaction {
namespace {

/**
 * Checks if `now` falls between `start` and `end` while supporting unbounded
 * `start` and `end`.
 */
bool InBounds(const std::optional<uint64_t>& start,
              const std::optional<uint64_t>& end,
              uint64_t now) {
  return start.value_or(now) <= now && now <= end.value_or(now);
}

}  // namespace

const TimelineSpan* Timeline::Open(int32_t pid,
                                   int32_t ppid,
                                   std::optional<int32_t> uid,
                                   uint64_t packet_ts,
                                   std::optional<uint64_t> event_ts) {
  const auto* current_span = cache_.Find(pid);

  // If the cached span shares a pid and ppid, it's the same span.
  if (current_span != nullptr && current_span->ppid_ == ppid) {
    return current_span;
  }

  if (current_span != nullptr) {
    CloseUnsafe(pid, event_ts.value_or(packet_ts));
  }

  TimelineSpan span;
  span.pid_ = pid;
  span.ppid_ = ppid;
  span.uid_ = uid;

  // A start time MUST be used when there was a previous span under `pid` (i.e.
  // a process tree is overriding a previous tree) or the caller is handling
  // a time specific event (e.g. new task).
  if (storage_.count(pid) != 0 || event_ts.has_value()) {
    span.start_ = event_ts.value_or(packet_ts);
  }

  return cache_.Insert(pid, span).first;
}

const TimelineSpan* Timeline::Close(uint64_t now, int32_t pid) {
  if (cache_.Find(pid) != nullptr) {
    return CloseUnsafe(pid, now);
  }

  return nullptr;
}

void Timeline::Flush() {
  // Move all spans from the cache to storage, leaving them as unbounded (end)
  // because `Flush()` will be called at the trace's end.
  for (auto it = cache_.GetIterator(); it; ++it) {
    storage_.emplace(it.key(), it.value());
  }

  cache_.Clear();
}

// Check storage before the cache because queries will happen after `Flush()`,
// so the pid is more likely to be in storage than in the cache.
std::optional<TimelineSpan> Timeline::QueryPid(uint64_t now,
                                               int32_t pid) const {
  // Check storage.
  const auto [storage_begin, storage_end] = storage_.equal_range(pid);

  for (auto it = storage_begin; it != storage_end; ++it) {
    if (InBounds(it->second.start_, it->second.end_, now)) {
      return it->second;
    }
  }

  // Check cache.
  if (const auto* span_ptr = cache_.Find(pid); span_ptr != nullptr) {
    if (InBounds(span_ptr->start_, span_ptr->end_, now)) {
      return *span_ptr;
    }
  }

  return std::nullopt;
}

const TimelineSpan* Timeline::CloseUnsafe(int32_t pid, uint64_t now) {
  TimelineSpan span = *cache_.Find(pid);
  span.end_ = now;

  cache_.Erase(pid);

  return &storage_.emplace(pid, span)->second;
}

}  // namespace perfetto::trace_redaction
