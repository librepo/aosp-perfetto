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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace perfetto::trace_redaction {

namespace {

/**
 * Order pid from lowest to greatest.
 */
bool lessThan(const Timeline::Row& left, const Timeline::Row& right) {
  return left.pid() < right.pid();
}

bool containsTimestamp(const Timeline::Row& row, uint64_t ts) {
  const bool outside =
      ts < row.start() || (row.end().has_value() && ts > row.end());

  return !outside;
}

}  // namespace

Timeline::Row::Row(int32_t pid,
                   int32_t ppid,
                   int32_t uid,
                   std::string name,
                   uint64_t start,
                   std::optional<uint64_t> end)
    : pid_(pid),
      ppid_(ppid),
      uid_(uid),
      name_(std::move(name)),
      start_(start),
      end_(end) {}

Timeline::~Timeline() = default;

Timeline::Timeline(std::vector<Row> rows) : rows_(std::move(rows)) {
  FinishInitialization();
}

Timeline::Timeline(std::initializer_list<Row> rows) : rows_(rows) {
  FinishInitialization();
}

void Timeline::FinishInitialization() {
  std::sort(rows_.begin(), rows_.end(), lessThan);

  const size_t end = rows_.size();

  for (size_t i = 0; i < end; i++) {
    // Use try_emplace() so that only the first insert will be saved. Must be
    // first for the scan to work.
    std::ignore = index_.try_emplace(rows_[i].pid(), i);
  }
}

std::optional<Timeline::Row> Timeline::Find(int32_t pid, uint64_t ts) const {
  // Find the index (in Rows) that reference `pid`.
  auto it = index_.find(pid);

  if (it == index_.cend()) {
    return std::nullopt;
  }

  // Scan through all rows with a matching pid, looking for that contains `ts`.
  const size_t row_count = rows_.size();

  for (size_t i = it->second; i < row_count; ++i) {
    const Row& row = rows_[i];

    if (containsTimestamp(row, ts)) {
      return row;
    }
  }

  return std::nullopt;
}

}  // namespace perfetto::trace_redaction
