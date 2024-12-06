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

#include "src/trace_processor/importers/perf/perf_event_stream.h"

#include <cstdint>
#include <limits>

#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/perf/id_index_record.h"
#include "src/trace_processor/importers/perf/perf_counter.h"
#include "src/trace_processor/importers/perf/perf_event_attr.h"
#include "src/trace_processor/tables/perf_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto::trace_processor::perf_importer {

// static
std::unique_ptr<PerfEventStream> PerfEventStream::ForTid(
    TraceProcessorContext* context,
    const PerfEventAttr* attr,
    uint32_t tid) {
  tables::LinuxPerfEventStreamTable::Row row;
  row.perf_event_attr = attr->attr_id();
  row.utid = context->process_tracker->GetOrCreateThread(tid);
  auto id =
      context->storage->mutable_linux_perf_event_stream_table()->Insert(row).id;

  return std::unique_ptr<PerfEventStream>(new PerfEventStream(context, id));
}

// static
std::unique_ptr<PerfEventStream> PerfEventStream::ForAttrWithId(
    TraceProcessorContext* context,
    const PerfEventAttr* attr,
    uint64_t id) {
  tables::LinuxPerfEventStreamTable::Row row;
  row.perf_event_attr = attr->attr_id();
  row.raw_stream_id = static_cast<int64_t>(id);
  auto event_stream_id =
      context->storage->mutable_linux_perf_event_stream_table()->Insert(row).id;

  return std::unique_ptr<PerfEventStream>(
      new PerfEventStream(context, event_stream_id));
}
// static
std::unique_ptr<PerfEventStream> PerfEventStream::ForIndexEntry(
    TraceProcessorContext* context,
    const PerfEventAttr* attr,
    const IdIndexEntry& entry) {
  tables::LinuxPerfEventStreamTable::Row row;
  row.perf_event_attr = attr->attr_id();
  if (entry.cpu != std::numeric_limits<uint64_t>::max()) {
    row.cpu = static_cast<uint32_t>(entry.cpu);
  }
  if (entry.tid != std::numeric_limits<uint64_t>::max()) {
    row.utid = context->process_tracker->GetOrCreateThread(
        static_cast<uint32_t>(entry.tid));
  }
  auto id =
      context->storage->mutable_linux_perf_event_stream_table()->Insert(row).id;

  return std::unique_ptr<PerfEventStream>(new PerfEventStream(context, id));
}

PerfEventStream::PerfEventStream(
    TraceProcessorContext* context,
    tables::LinuxPerfEventStreamTable::Id event_stream_id)
    : event_stream_id_(event_stream_id),
      counter_(context->storage->mutable_linux_perf_read_group_table(),
               event_stream_id_) {}

}  // namespace perfetto::trace_processor::perf_importer
