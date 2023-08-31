/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/importers/perf/perf_data_parser.h"
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/sorter/trace_sorter.h"

namespace perfetto {
namespace trace_processor {

namespace {
struct BlobReader {
  const TraceBlobView& blob_;
  uint64_t current_offset = 0;
  PerfDataParser::PerfFileSection current_section;

  explicit BlobReader(const TraceBlobView& blob) : blob_(blob) {}

  template <typename T>
  T Read(uint64_t offset) {
    return *reinterpret_cast<const T*>(blob_.data() + offset);
  }

  // template <typename T>
  // T ReadNext() {
  //   PERFETTO_CHECK(current_offset + sizeof(T) < current_section.end());
  //   T res = *reinterpret_cast<const T*>(blob_.data() + current_offset);
  //   current_offset += sizeof(T);
  //   return res;
  // }

  // void Jump(const PerfDataParser::PerfFileSection& section) {
  //   current_section = section;
  //   current_offset = current_section.offset;
  // }
};
}  // namespace

using base::StringSplitter;

PerfDataParser::PerfDataParser(TraceProcessorContext* ctx) : ctx_(ctx) {
  base::ignore_result(ctx_);
}
PerfDataParser::~PerfDataParser() = default;

util::Status PerfDataParser::Parse(TraceBlobView blob) {
  BlobReader reader(blob);
  // Parsing the header
  if (!header_parsed_) {
    header_ = reader.Read<PerfHeader>(0);
    PERFETTO_CHECK(header_.size == sizeof(PerfHeader));
    header_parsed_ = true;
  }
  PERFETTO_CHECK(header_.attr_size == sizeof(PerfFileAttr));

  PERFETTO_ELOG("blob size %lu", blob.size());
  PERFETTO_ELOG("attr size %lu, num_attrs %lu", header_.attr_size,
                header_.num_attrs());
  PERFETTO_ELOG("attrs offset %lu and size %lu", header_.attrs.offset,
                header_.attrs.size);
  PERFETTO_ELOG("data offset %lu and size %lu", header_.data.offset,
                header_.data.size);
  PERFETTO_ELOG("event_types offset %lu and size %lu",
                header_.event_types.offset, header_.event_types.size);

  // Get attrs with ids.
  // Ids match with the `.id` of perf sample.
  // TODO: remove `elog_num_ids`
  uint64_t elog_num_ids = 0;
  for (uint64_t i = header_.attrs.offset; i < header_.attrs.end();
       i += header_.attr_size) {
    auto attr_file = reader.Read<PerfFileAttr>(i);
    PERFETTO_CHECK(attr_file.ids.size % sizeof(uint64_t) == 0);
    std::vector<uint64_t> ids;
    for (uint64_t j = attr_file.ids.offset; j < attr_file.ids.end();
         j += sizeof(uint64_t)) {
      ids.push_back(reader.Read<uint64_t>(j));
      elog_num_ids++;
    }
    attrs_.push_back({attr_file.attr, ids});
  }
  PERFETTO_ELOG("ids count: %lu", elog_num_ids);

  uint32_t perf_events_count = 0;
  std::vector<perf_event_type> types;
  perf_event_header ev_header;
  // TODO: remove `elog_num_ids`
  uint64_t elog_perf_record_sample = 0;
  // Parsing the stream of the data
  for (data_offset_ = header_.data.offset; data_offset_ < header_.data.end();
       data_offset_ += ev_header.size, perf_events_count++) {
    ev_header = reader.Read<perf_event_header>(data_offset_);
    types.push_back(static_cast<perf_event_type>(ev_header.type));
    if (ev_header.type == perf_event_type::PERF_RECORD_SAMPLE) {
      elog_perf_record_sample++;
    }
    if (ev_header.type > 21) {
      PERFETTO_ELOG("non standard event type: %u, samples before %zu",
                    ev_header.type, elog_perf_record_sample);
    }
  }
  PERFETTO_ELOG("record samples count %lu", elog_perf_record_sample);
  PERFETTO_ELOG("found %d events", perf_events_count);
  PERFETTO_FATAL("not implemented further");

  return util::OkStatus();
}

void PerfDataParser::NotifyEndOfFile() {}

}  // namespace trace_processor
}  // namespace perfetto
