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
#include "src/trace_processor/importers/perf/perf_data_utils.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/sorter/trace_sorter.h"

namespace perfetto {
namespace trace_processor {

namespace {
std::vector<uint64_t> ReadVectorFromBuffer(std::vector<uint8_t>& buffer,
                                           uint64_t buffer_offset,
                                           uint64_t size) {
  std::vector<uint64_t> res;
  for (uint64_t i = 0; i < size; i++) {
    uint64_t val =
        *reinterpret_cast<const uint64_t*>(buffer.data() + buffer_offset);
    res.push_back(val);
  }
  return res;
}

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
    : context_(ctx),
      tracker_(PerfDataTracker::GetOrCreate(context_)),
      reader_() {}

PerfDataTokenizer::~PerfDataTokenizer() = default;

PerfDataTracker::Mmap2Record PerfDataTokenizer::ParseMmap2Record(
    perfetto::trace_processor::perf_utils::Reader& reader,
    uint64_t record_size) {
  uint64_t start_offset = reader.current_file_offset();
  PerfDataTracker::Mmap2Record record;
  reader.Read(record.num);
  uint64_t bytes_left =
      record_size - sizeof(PerfDataTracker::Mmap2Record::Numeric);
  std::vector<char> filename_buffer = reader.ReadVector<char>(bytes_left);
  if (filename_buffer.back() != '\0') {
    PERFETTO_FATAL("Invalid MMAP2 record: filename is not null terminated.");
  }
  record.filename = std::string(filename_buffer.begin(), filename_buffer.end());
  PERFETTO_CHECK(reader.current_file_offset() == start_offset + record_size);
  return record;
}

util::Status PerfDataTokenizer::Parse(TraceBlobView blob) {
  reader_.UpdateBlob(&blob);
  base::ignore_result(sample_type_debug(0));

  // Parse header.
  if (!header_parsed_) {
    if (!reader_.CanAccessFileRange(0, sizeof(PerfHeader))) {
      return base::OkStatus();
    }
    reader_.Read(header_);
    PERFETTO_CHECK(header_.size == sizeof(PerfHeader));
    PERFETTO_CHECK(header_.attr_size ==
                   sizeof(perf_event_attr) +
                       sizeof(PerfDataTracker::PerfFileSection));

    if (header_.attrs.offset > header_.data.offset) {
      return base::ErrStatus(
          "Can only import files where samples are located after the "
          "metadata.");
    }
    header_parsed_ = true;
  }

  // Save buffer between header and attrs, with the hope that it will used by
  // attributes as ids placeholder.
  if (!parse_ids_buffer) {
    if (!reader_.CanAccessFileRange(header_.size, header_.attrs.offset)) {
      return base::OkStatus();
    }
    uint64_t buffer_size =
        (header_.attrs.offset - header_.size) / sizeof(uint8_t);
    maybe_ids_buffer = reader_.ReadVector<uint8_t>(buffer_size);
    parse_ids_buffer = true;
  }

  // Parse attrs.
  if (!attrs_parsed_) {
    if (!reader_.CanAccessFileRange(header_.attrs.offset,
                                    header_.attrs.end())) {
      return base::OkStatus();
    }
    reader_.SetNewFileOffset(header_.attrs.offset);
    PerfDataTracker::PerfFileAttr attr;
    for (uint64_t i = header_.attrs.offset; i < header_.attrs.end();
         i += header_.attr_size) {
      reader_.Read(attr);
      PERFETTO_CHECK(attr.ids.size % sizeof(uint64_t) == 0);
      ids_start_ = std::min(ids_start_, attr.ids.offset);
      ids_end_ = std::max(ids_end_, attr.ids.end());
      attrs_.push_back(attr);
    }
    attrs_parsed_ = true;
  }

  // Parse attr ids if ids are located in a previously read buffer.
  if (!attr_ids_parsed_ && ids_start_ == header_.size &&
      ids_end_ <= header_.attrs.offset) {
    for (const auto& attr_file : attrs_) {
      uint64_t size = attr_file.ids.size / sizeof(uint64_t);
      std::vector<uint64_t> ids = ReadVectorFromBuffer(
          maybe_ids_buffer, attr_file.ids.offset - ids_start_, size);
      tracker_->PushAttrAndIds({attr_file.attr, std::move(ids)});
    }
    attr_ids_parsed_ = true;
    maybe_ids_buffer.clear();
    tracker_->ComputeCommonSampleType();

    // After parsing the ids we will parse the data.
    reader_.SetNewFileOffset(header_.data.offset);
  }

  // Parse attr ids from further in the file.
  if (!attr_ids_parsed_) {
    if (!reader_.CanAccessFileRange(ids_start_, ids_end_)) {
      return base::OkStatus();
    }
    for (const auto& attr_file : attrs_) {
      reader_.SetNewFileOffset(attr_file.ids.offset);
      tracker_->PushAttrAndIds(
          {attr_file.attr, reader_.ReadVector<uint64_t>(attr_file.ids.size /
                                                        sizeof(uint64_t))});
    }
    attr_ids_parsed_ = true;
    tracker_->ComputeCommonSampleType();

    // After parsing the ids we will parse the data.
    reader_.SetNewFileOffset(header_.data.offset);
  }

  while (reader_.current_file_offset() < header_.data.end()) {
    // Make sure |perf_event_header| of the sample is available.
    if (!last_sample_header.has_value() &&
        !reader_.CanReadSize(sizeof(perf_event_header))) {
      return base::OkStatus();
    }
    if (!last_sample_header.has_value()) {
      reader_.ReadOptional(last_sample_header);
    }

    // Check whether we would be able to parse sample.
    if (!reader_.CanReadSize(last_sample_header->size)) {
      return base::OkStatus();
    }

    uint64_t record_offset = reader_.current_file_offset();
    uint64_t record_size = last_sample_header->size - sizeof(perf_event_header);
    switch (last_sample_header->type) {
      case PERF_RECORD_SAMPLE: {
        PerfDataTracker::PerfSample sample = tracker_->ParseSample(reader_);
        if (!sample.ts.has_value())
          continue;
        TraceBlobView tbv(blob.blob(), record_offset,
                          static_cast<uint32_t>(record_size));
        context_->sorter->PushTraceBlobView(static_cast<int64_t>(*sample.ts),
                                            std::move(tbv));
        break;
      }
      case PERF_RECORD_MMAP2: {
        PERFETTO_CHECK(last_sample_header->size >=
                       sizeof(PerfDataTracker::Mmap2Record::Numeric));
        auto record = ParseMmap2Record(reader_, record_size);
        tracker_->PushMmap2Record(record);
        break;
      }
      default:
        break;
    }

    last_sample_header.reset();
    reader_.SetNewFileOffset(record_offset + record_size);
  }

  return util::OkStatus();
}

void PerfDataTokenizer::NotifyEndOfFile() {}

}  // namespace trace_processor
}  // namespace perfetto
