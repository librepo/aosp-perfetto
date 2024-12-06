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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_COUNTER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_COUNTER_H_

#include <cstdint>
#include <optional>

#include "src/trace_processor/tables/perf_tables_py.h"

namespace perfetto::trace_processor::perf_importer {

// Helper class to keep track of perf counters and convert delta values found in
// perf files to absolute values needed for the perfetto counter table.
class PerfCounter {
 public:
  PerfCounter(tables::LinuxPerfReadGroupTable* counter_table,
              tables::LinuxPerfEventStreamTable::Id stream_id)
      : counter_table_(*counter_table), stream_id_(stream_id) {}

  tables::LinuxPerfReadGroupTable::Id AddDelta(uint64_t delta);
  tables::LinuxPerfReadGroupTable::Id AddCount(
      uint64_t count,
      std::optional<tables::LinuxPerfReadGroupTable::Id> set_id);

 private:
  tables::LinuxPerfReadGroupTable& counter_table_;
  tables::LinuxPerfEventStreamTable::Id stream_id_;
  uint64_t last_count_{0};
};

}  // namespace perfetto::trace_processor::perf_importer

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_COUNTER_H_
