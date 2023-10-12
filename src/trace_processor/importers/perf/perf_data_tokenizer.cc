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

#include "src/trace_processor/importers/perf/perf_data_tokenizer.h"
#include <cstdint>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/perf/perf_data_tracker.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/sorter/trace_sorter.h"

namespace perfetto {
namespace trace_processor {

namespace {
std::vector<perf_event_sample_format> sample_type_debug(uint64_t type) {
  std::vector<perf_event_sample_format> res;
  if (type & PERF_SAMPLE_IDENTIFIER) {
    res.push_back(PERF_SAMPLE_IDENTIFIER);
    PERFETTO_ELOG("PERF_SAMPLE_IDENTIFIER");
  }

  if (type & PERF_SAMPLE_IP) {
    res.push_back(PERF_SAMPLE_IP);
    PERFETTO_ELOG("PERF_SAMPLE_IP");
  }

  if (type & PERF_SAMPLE_TID) {
    res.push_back(PERF_SAMPLE_TID);
    PERFETTO_ELOG("PERF_SAMPLE_TID");
  }

  if (type & PERF_SAMPLE_TIME) {
    res.push_back(PERF_SAMPLE_TIME);
    PERFETTO_ELOG("PERF_SAMPLE_TIME");
  }

  if (type & PERF_SAMPLE_ADDR) {
    res.push_back(PERF_SAMPLE_ADDR);
    PERFETTO_ELOG("PERF_SAMPLE_ADDR");
  }

  if (type & PERF_SAMPLE_ID) {
    res.push_back(PERF_SAMPLE_ID);
    PERFETTO_ELOG("PERF_SAMPLE_ID");
  }

  if (type & PERF_SAMPLE_STREAM_ID) {
    res.push_back(PERF_SAMPLE_STREAM_ID);
    PERFETTO_ELOG("PERF_SAMPLE_STREAM_ID");
  }

  if (type & PERF_SAMPLE_CPU) {
    res.push_back(PERF_SAMPLE_CPU);
    PERFETTO_ELOG("PERF_SAMPLE_CPU");
  }

  if (type & PERF_SAMPLE_PERIOD) {
    res.push_back(PERF_SAMPLE_PERIOD);
    PERFETTO_ELOG("PERF_SAMPLE_PERIOD");
  }

  if (type & PERF_SAMPLE_READ) {
    res.push_back(PERF_SAMPLE_READ);
    PERFETTO_ELOG("PERF_SAMPLE_READ");
  }

  if (type & PERF_SAMPLE_CALLCHAIN) {
    res.push_back(PERF_SAMPLE_CALLCHAIN);
    PERFETTO_ELOG("PERF_SAMPLE_CALLCHAIN");
  }

  if (type & PERF_SAMPLE_RAW) {
    res.push_back(PERF_SAMPLE_RAW);
    PERFETTO_ELOG("PERF_SAMPLE_RAW");
  }

  if (type & PERF_SAMPLE_BRANCH_STACK) {
    res.push_back(PERF_SAMPLE_BRANCH_STACK);
    PERFETTO_ELOG("PERF_SAMPLE_BRANCH_STACK");
  }

  if (type & PERF_SAMPLE_REGS_USER) {
    res.push_back(PERF_SAMPLE_REGS_USER);
    PERFETTO_ELOG("PERF_SAMPLE_REGS_USER");
  }

  if (type & PERF_SAMPLE_STACK_USER) {
    res.push_back(PERF_SAMPLE_STACK_USER);
    PERFETTO_ELOG("PERF_SAMPLE_STACK_USER");
  }

  if (type & PERF_SAMPLE_WEIGHT || type & PERF_SAMPLE_WEIGHT_STRUCT) {
    res.push_back(PERF_SAMPLE_WEIGHT);
    PERFETTO_ELOG("PERF_SAMPLE_WEIGHT");
  }

  if (type & PERF_SAMPLE_DATA_SRC) {
    res.push_back(PERF_SAMPLE_DATA_SRC);
    PERFETTO_ELOG("PERF_SAMPLE_DATA_SRC");
  }

  if (type & PERF_SAMPLE_TRANSACTION) {
    res.push_back(PERF_SAMPLE_TRANSACTION);
    PERFETTO_ELOG("PERF_SAMPLE_TRANSACTION");
  }

  if (type & PERF_SAMPLE_REGS_INTR) {
    res.push_back(PERF_SAMPLE_REGS_INTR);
    PERFETTO_ELOG("PERF_SAMPLE_REGS_INTR");
  }

  if (type & PERF_SAMPLE_PHYS_ADDR) {
    res.push_back(PERF_SAMPLE_PHYS_ADDR);
    PERFETTO_ELOG("PERF_SAMPLE_PHYS_ADDR");
  }

  if (type & PERF_SAMPLE_CGROUP) {
    res.push_back(PERF_SAMPLE_CGROUP);
    PERFETTO_ELOG("PERF_SAMPLE_CGROUP");
  }

  if (type & PERF_SAMPLE_DATA_PAGE_SIZE) {
    res.push_back(PERF_SAMPLE_DATA_PAGE_SIZE);
    PERFETTO_ELOG("PERF_SAMPLE_DATA_PAGE_SIZE");
  }

  if (type & PERF_SAMPLE_CODE_PAGE_SIZE) {
    res.push_back(PERF_SAMPLE_CODE_PAGE_SIZE);
    PERFETTO_ELOG("PERF_SAMPLE_CODE_PAGE_SIZE");
  }

  if (type & PERF_SAMPLE_AUX) {
    res.push_back(PERF_SAMPLE_AUX);
    PERFETTO_ELOG("PERF_SAMPLE_AUX");
  }

  return res;
}

}  // namespace

PerfDataTokenizer::PerfDataTokenizer(TraceProcessorContext* ctx)
    : context_(ctx), tracker_(PerfDataTracker::GetOrCreate(context_)) {}

PerfDataTokenizer::~PerfDataTokenizer() = default;

PerfDataTracker::Mmap2Record PerfDataTokenizer::ParseMmap2Record(
    perfetto::trace_processor::perf_utils::Reader& reader,
    uint64_t sample_offset,
    uint64_t record_size) {
  reader.set_offset(sample_offset);
  PerfDataTracker::Mmap2Record record;
  reader.Read(record.num);
  uint64_t bytes_left =
      record_size - sizeof(PerfDataTracker::Mmap2Record::Numeric);
  std::vector<char> filename_buffer = reader.ReadVector<char>(bytes_left);
  if (filename_buffer.back() != '\0') {
    PERFETTO_FATAL("Invalid MMAP2 record: filename is not null terminated.");
  }
  record.filename = std::string(filename_buffer.begin(), filename_buffer.end());
  return record;
}

util::Status PerfDataTokenizer::Parse(TraceBlobView blob) {
  // If the there is no enough data in the blob to read the next object, add to
  // the buffer and return.
  if (blob.size() + buffer_.size() < next_read_size_) {
    buffer_.insert(buffer_.end(), blob.data(), blob.data() + blob.length());
    return base::OkStatus();
  }

  // Reader should be able to read the next object.
  perfetto::trace_processor::perf_utils::Reader reader(blob, buffer_,
                                                       blob_offset_into_file_);

  // Parsing the header
  if (!header_parsed_) {
    header_ = reader.ReadFromOffset<PerfHeader>(0);
    PERFETTO_CHECK(header_.size == sizeof(PerfHeader));
    header_parsed_ = true;

    PERFETTO_CHECK(header_.attr_size ==
                   sizeof(perf_event_attr) +
                       sizeof(PerfDataTracker::PerfFileSection));
    PERFETTO_ELOG("%s", header_.debug_string().c_str());
  }

  // Get attrs with ids.
  // Ids match with the `.id` of perf sample.
  if (!attrs_parsed_) {
    for (uint64_t i = header_.attrs.offset; i < header_.attrs.end();
         i += header_.attr_size) {
      auto attr_file = reader.ReadFromOffset<PerfDataTracker::PerfFileAttr>(i);
      sample_type_debug(attr_file.attr.sample_type);
      PERFETTO_CHECK(attr_file.ids.size % sizeof(uint64_t) == 0);
      reader.set_offset(attr_file.ids.offset);
      tracker_->PushAttrAndIds(
          {attr_file.attr,
           reader.ReadVector<uint64_t>(attr_file.ids.size / sizeof(uint64_t))});
    }
    attrs_parsed_ = true;
    tracker_->ComputeCommonSampleType();
  }

  perf_event_header ev_header;
  // Parsing the stream of the data
  for (file_offset_ = header_.data.offset; file_offset_ < header_.data.end();
       file_offset_ += ev_header.size) {
    ev_header = reader.ReadFromOffset<perf_event_header>(file_offset_);
    uint64_t record_offset = file_offset_ + sizeof(perf_event_header);
    switch (ev_header.type) {
      case PERF_RECORD_SAMPLE: {
        PerfDataTracker::PerfSample sample =
            tracker_->ParseSample(reader, record_offset);
        if (!sample.ts.has_value())
          continue;
        TraceBlobView tbv(blob.blob(), record_offset - blob_offset_into_file_,
                          ev_header.size);
        context_->sorter->PushTraceBlobView(static_cast<int64_t>(*sample.ts),
                                            std::move(tbv));
        break;
      }
      case PERF_RECORD_MMAP: {
        break;
      }
      case PERF_RECORD_MMAP2: {
        auto record = ParseMmap2Record(reader, record_offset, ev_header.size);
        tracker_->PushMmap2Record(record);
        break;
      }
      default:
        break;
    }
  }
  blob_offset_into_file_ += blob.length();
  return util::OkStatus();
}

void PerfDataTokenizer::NotifyEndOfFile() {}

}  // namespace trace_processor
}  // namespace perfetto
