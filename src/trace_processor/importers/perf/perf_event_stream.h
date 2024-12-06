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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_EVENT_STREAM_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_EVENT_STREAM_H_

#include <sys/types.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/importers/perf/perf_counter.h"
#include "src/trace_processor/tables/perf_tables_py.h"

namespace perfetto::trace_processor {

class TraceProcessorContext;

namespace perf_importer {

class PerfSession;
class PerfEventAttr;
struct IdIndexEntry;

// Represents the stream of events for a linux performance counter returned by a
// perf_event_open call.
//
// Performance counters are accessed via the file descriptor returned by
// perf_event_open. Each is associated with an id. There are 3 params to this
// call:
//   * perf_event_attr: Describes what event we want to sample
//   * cpu: Restricts the counter to a specific cpu (-1 for all cpus)
//   * tid: The counter is attached to a given thread, and counts events of that
//          thread only. (-1 counts all events)
//
// Note both cpu and tid can not be -1.
// tid != -1 & cpu == -1: Per thread counter that counts events of that thread
// only across all cpus.
// tid == -1 & cpu != -1: Per cpu counter that counts all events on this cpu.
//
// Sadly in the perf file we only have indirect information was what combination
// of tid and cpu was used. This is unfortunate as this information is key to
// determine if th counter is per thread or per cpu. This class encodes a bunch
// of heuristics to determine this. (Note simpleperf and linux perf behave
// slightly differently wrt what info is available.)
class PerfEventStream {
 public:
  static std::unique_ptr<PerfEventStream> ForTid(TraceProcessorContext* context,
                                                 const PerfEventAttr* attr,
                                                 uint32_t tid);
  static std::unique_ptr<PerfEventStream> ForAttrWithId(
      TraceProcessorContext* context,
      const PerfEventAttr* attr,
      uint64_t id);
  static std::unique_ptr<PerfEventStream> ForIndexEntry(
      TraceProcessorContext* context,
      const PerfEventAttr* attr,
      const IdIndexEntry& entry);

  tables::LinuxPerfEventStreamTable::Id event_stream_id() const {
    return event_stream_id_;
  }
  PerfCounter* mutable_counter() { return &counter_; }

 private:
  PerfEventStream(TraceProcessorContext* context,
                  tables::LinuxPerfEventStreamTable::Id event_stream_id);
  tables::LinuxPerfEventStreamTable::Id event_stream_id_;
  PerfCounter counter_;
};

}  // namespace perf_importer
}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_EVENT_STREAM_H_
