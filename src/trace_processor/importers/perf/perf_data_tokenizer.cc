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
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/perf/perf_data_reader.h"
#include "src/trace_processor/importers/perf/perf_data_tracker.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/sorter/trace_sorter.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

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

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseHeader() {
  if (!reader_.CanReadSize(sizeof(PerfHeader))) {
    return NoSpace;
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

  if (header_.size == header_.attrs.offset) {
    parsing_state_ = Attrs;
  } else {
    parsing_state_ = AfterHeaderBuffer;
  }
  return Success;
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseAfterHeaderBuffer() {
  if (!reader_.CanAccessFileRange(header_.size, header_.attrs.offset)) {
    return NoSpace;
  }
  after_header_buffer_.resize((header_.attrs.offset - header_.size) /
                              sizeof(uint8_t));
  reader_.ReadVector(after_header_buffer_);
  parsing_state_ = Attrs;
  return Success;
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseAttrs() {
  if (!reader_.CanAccessFileRange(header_.attrs.offset, header_.attrs.end())) {
    return NoSpace;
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

  if (ids_start_ == header_.size && ids_end_ <= header_.attrs.offset) {
    parsing_state_ = AttrIdsFromBuffer;
  } else {
    parsing_state_ = AttrIds;
  }
  return Success;
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseAttrIds() {
  if (!reader_.CanAccessFileRange(ids_start_, ids_end_)) {
    return NoSpace;
  }
  for (const auto& attr_file : attrs_) {
    reader_.SetNewFileOffset(attr_file.ids.offset);
    std::vector<uint64_t> ids(attr_file.ids.size / sizeof(uint64_t));
    reader_.ReadVector(ids);
    tracker_->PushAttrAndIds({attr_file.attr, std::move(ids)});
  }
  tracker_->ComputeCommonSampleType();

  // After parsing the ids we will parse the data.
  reader_.SetNewFileOffset(header_.data.offset);
  parsing_state_ = Records;
  return Success;
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseAttrIdsFromBuffer() {
  for (const auto& attr_file : attrs_) {
    uint64_t size = attr_file.ids.size / sizeof(uint64_t);
    std::vector<uint64_t> ids = ReadVectorFromBuffer(
        after_header_buffer_, attr_file.ids.offset - ids_start_, size);
    tracker_->PushAttrAndIds({attr_file.attr, std::move(ids)});
  }
  after_header_buffer_.clear();
  tracker_->ComputeCommonSampleType();

  // After parsing the ids we will parse the data.
  reader_.SetNewFileOffset(header_.data.offset);
  parsing_state_ = Records;
  return Success;
}

PerfDataTracker::Mmap2Record PerfDataTokenizer::ParseMmap2Record(
    perfetto::trace_processor::perf_importer::Reader& reader,
    uint64_t record_size) {
  uint64_t start_offset = reader.current_file_offset();
  PerfDataTracker::Mmap2Record record;
  reader.Read(record.num);
  std::vector<char> filename_buffer(
      record_size - sizeof(PerfDataTracker::Mmap2Record::Numeric));
  reader_.ReadVector(filename_buffer);
  if (filename_buffer.back() != '\0') {
    PERFETTO_FATAL("Invalid MMAP2 record: filename is not null terminated.");
  }
  record.filename = std::string(filename_buffer.begin(), filename_buffer.end());
  PERFETTO_CHECK(reader.current_file_offset() == start_offset + record_size);
  return record;
}

util::Status PerfDataTokenizer::Parse(TraceBlobView blob) {
  reader_.Append(blob.copy());
  base::ignore_result(sample_type_debug(0));

  if (parsing_state_ == Header) {
    base::StatusOr<ParsingResult> parsed = ParseHeader();
    if (!parsed.ok())
      return parsed.status();
    if (*parsed == NoSpace)
      return base::OkStatus();
  }

  // If needed, save the space between header and attrs.
  if (parsing_state_ == AfterHeaderBuffer) {
    base::StatusOr<ParsingResult> parsed = ParseAfterHeaderBuffer();
    if (!parsed.ok())
      return parsed.status();
    if (*parsed == NoSpace)
      return base::OkStatus();
  }

  if (parsing_state_ == Attrs) {
    base::StatusOr<ParsingResult> parsed = ParseAttrs();
    if (!parsed.ok())
      return parsed.status();
    if (*parsed == NoSpace)
      return base::OkStatus();
  }

  if (parsing_state_ == AttrIdsFromBuffer) {
    base::StatusOr<ParsingResult> parsed = ParseAttrIdsFromBuffer();
    if (!parsed.ok())
      return parsed.status();
    if (*parsed == NoSpace)
      return base::OkStatus();
  }

  if (parsing_state_ == AttrIds) {
    base::StatusOr<ParsingResult> parsed = ParseAttrIds();
    if (!parsed.ok())
      return parsed.status();
    if (*parsed == NoSpace)
      return base::OkStatus();
  }

  PERFETTO_CHECK(parsing_state_ == Records);
  while (reader_.current_file_offset() < header_.data.end()) {
    // Make sure |perf_event_header| of the sample is available.
    if (!reader_.CanReadSize(sizeof(perf_event_header))) {
      return base::OkStatus();
    }

    perf_event_header ev_header;
    reader_.Peek(ev_header);
    PERFETTO_CHECK(ev_header.size >= sizeof(perf_event_header));

    if (!reader_.CanReadSize(ev_header.size)) {
      return base::OkStatus();
    }

    reader_.Skip<perf_event_header>();
    uint64_t record_offset = reader_.current_file_offset();
    uint64_t record_size = ev_header.size - sizeof(perf_event_header);

    switch (ev_header.type) {
      case PERF_RECORD_SAMPLE: {
        TraceBlobView tbv = reader_.GetTraceBlobView(record_size);
        PerfDataTracker::PerfSample sample = tracker_->ParseSample(reader_);
        if (!sample.ts.has_value())
          continue;
        context_->sorter->PushTraceBlobView(static_cast<int64_t>(*sample.ts),
                                            std::move(tbv));
        break;
      }
      case PERF_RECORD_MMAP2: {
        PERFETTO_CHECK(ev_header.size >=
                       sizeof(PerfDataTracker::Mmap2Record::Numeric));
        auto record = ParseMmap2Record(reader_, record_size);
        tracker_->PushMmap2Record(record);
        break;
      }
      default:
        break;
    }

    reader_.SetNewFileOffset(record_offset + record_size);
  }

  return util::OkStatus();
}

void PerfDataTokenizer::NotifyEndOfFile() {}

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto
