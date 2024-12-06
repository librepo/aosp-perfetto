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

#include "src/trace_processor/importers/perf/perf_counter.h"

#include <cstdint>

#include "perfetto/base/logging.h"

namespace perfetto::trace_processor::perf_importer {

tables::LinuxPerfReadGroupTable::Id PerfCounter::AddDelta(uint64_t delta) {
  last_count_ += delta;
  return counter_table_
      .Insert({stream_id_, counter_table_.row_count(),
               static_cast<int64_t>(last_count_)})
      .id;
}

tables::LinuxPerfReadGroupTable::Id PerfCounter::AddCount(
    uint64_t count,
    std::optional<tables::LinuxPerfReadGroupTable::Id> set_id) {
  PERFETTO_CHECK(count >= last_count_);
  last_count_ = count;
  return counter_table_
      .Insert({stream_id_, set_id ? set_id->value : counter_table_.row_count(),
               static_cast<int64_t>(last_count_)})
      .id;
}

}  // namespace perfetto::trace_processor::perf_importer
