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
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/sorter/trace_sorter.h"

namespace perfetto {
namespace trace_processor {

namespace {

uint64_t ComputeCommonSampleType(
    const std::vector<PerfDataTokenizer::AttrAndIds>& attrs) {
  if (attrs.empty()) {
    return 0;
  }
  uint64_t common_sample_type = std::numeric_limits<uint64_t>::max();
  for (const auto& a : attrs) {
    common_sample_type &= a.attr.sample_type;
  }
  return common_sample_type;
}

struct BlobReader {
  const TraceBlobView& blob_;
  uint64_t current_offset = 0;
  PerfDataTokenizer::PerfFileSection current_section;

  explicit BlobReader(const TraceBlobView& blob) : blob_(blob) {}

  template <typename T>
  T ReadFromOffset(uint64_t offset) {
    return *reinterpret_cast<const T*>(blob_.data() + offset);
  }

  template <typename T>
  void Skip() {
    current_offset += sizeof(T);
  }

  template <typename T>
  T Read() {
    auto res = *reinterpret_cast<const T*>(blob_.data() + current_offset);
    current_offset += sizeof(T);
    return res;
  }

  template <typename T>
  std::vector<T> ReadVector(uint64_t el_count) {
    std::vector<T> res;
    for (uint32_t i = 0; i < el_count; i++) {
      res.push_back(Read<T>());
    }
    return res;
  }

  void set_offset(uint64_t offset) { current_offset = offset; }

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

std::vector<perf_event_sample_format> parse_type(uint64_t type) {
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

using base::StringSplitter;

PerfDataTokenizer::PerfDataTokenizer(TraceProcessorContext* ctx)
    : context_(ctx) {
  base::ignore_result(context_);
}
PerfDataTokenizer::~PerfDataTokenizer() = default;

PerfDataTokenizer::PerfSample PerfDataTokenizer::ParsePerfSample(
    const TraceBlobView& blob,
    uint64_t sample_offset) {
  uint64_t sample_type = common_sample_type_;
  BlobReader reader(blob);
  reader.set_offset(sample_offset);
  PerfSample sample;

  if (sample_type & PERF_SAMPLE_IDENTIFIER) {
    uint64_t id = reader.Read<uint64_t>();
    sample.id = id;
    if (auto attr = Find(id); attr) {
      sample_type = attr->sample_type;
    }
    PERFETTO_ELOG("CHEESE");
    PERFETTO_FATAL("No attr for sample_id: %lu", id);
  }

  if (sample_type & PERF_SAMPLE_IP) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_TID) {
    sample.pid = reader.Read<uint32_t>();
    sample.tid = reader.Read<uint32_t>();
  }

  if (sample_type & PERF_SAMPLE_TIME) {
    sample.time = reader.Read<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_ADDR) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_ID) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_STREAM_ID) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_CPU) {
    sample.cpu = reader.Read<uint32_t>();
    // Ignore next uint32_t res
    reader.Skip<uint32_t>();
  }

  if (sample_type & PERF_SAMPLE_PERIOD) {
    reader.Skip<uint64_t>();
  }

  if (sample_type & PERF_SAMPLE_READ) {
    PERFETTO_FATAL("PERF_SAMPLE_READ not supported");
  }

  if (sample_type & PERF_SAMPLE_CALLCHAIN) {
    uint64_t vec_size = reader.Read<uint64_t>();
    sample.callchain = reader.ReadVector<uint64_t>(vec_size);
  }

  return sample;
}

PerfDataTokenizer::Mmap2Record PerfDataTokenizer::ParseMmap2Record(
    const TraceBlobView& blob,
    uint64_t sample_offset,
    uint64_t record_size) {
  auto reader = BlobReader(blob);
  reader.set_offset(sample_offset);
  Mmap2Record record;
  record.num = reader.Read<Mmap2Record::Numeric>();
  uint64_t bytes_left = record_size - sizeof(Mmap2Record::Numeric);
  std::vector<char> filename_buffer = reader.ReadVector<char>(bytes_left);
  if (filename_buffer.back() != '\0') {
    PERFETTO_FATAL("Invalid MMAP2 record: filename is not null terminated.");
  }
  record.filename = std::string(filename_buffer.begin(), filename_buffer.end());
  return record;
}

util::Status PerfDataTokenizer::Parse(TraceBlobView blob) {
  BlobReader reader(blob);
  // Parsing the header
  if (!header_parsed_) {
    header_ = reader.ReadFromOffset<PerfHeader>(0);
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
  for (uint64_t i = header_.attrs.offset; i < header_.attrs.end();
       i += header_.attr_size) {
    auto attr_file = reader.ReadFromOffset<PerfFileAttr>(i);
    parse_type(attr_file.attr.sample_type);
    PERFETTO_CHECK(attr_file.ids.size % sizeof(uint64_t) == 0);
    reader.set_offset(attr_file.ids.offset);
    attrs_.push_back(
        {attr_file.attr,
         reader.ReadVector<uint64_t>(attr_file.ids.size / sizeof(uint64_t))});
  }
  common_sample_type_ = ComputeCommonSampleType(attrs_);

  uint32_t perf_events_count = 0;
  perf_event_header ev_header;
  uint64_t elog_perf_record_sample = 0;

  // Parsing the stream of the data
  for (data_offset_ = header_.data.offset; data_offset_ < header_.data.end();
       data_offset_ += ev_header.size, perf_events_count++) {
    ev_header = reader.ReadFromOffset<perf_event_header>(data_offset_);
    uint64_t record_offset = data_offset_ + sizeof(perf_event_header);
    switch (ev_header.type) {
      case PERF_RECORD_SAMPLE: {
        PerfSample sample = ParsePerfSample(blob, record_offset);
        // PERFETTO_ELOG("Sample - tid: %u, pid: %u, callchain len: %zu",
        //               sample.tid, sample.pid, sample.callchain.size());
        break;
      }

      case PERF_RECORD_MMAP: {
        PERFETTO_ELOG("MMAP");
        break;
      }

      case PERF_RECORD_MMAP2: {
        Mmap2Record record =
            ParseMmap2Record(blob, record_offset, ev_header.size);
        PERFETTO_ELOG("Mmap2 filename: %s", record.filename.c_str());
        break;
      }

      default:
        PERFETTO_ELOG("Other: %u", ev_header.type);
        break;
    }
  }
  PERFETTO_ELOG("record samples count %lu", elog_perf_record_sample);
  PERFETTO_ELOG("found %d events", perf_events_count);
  PERFETTO_FATAL("not implemented further");

  return util::OkStatus();
}

void PerfDataTokenizer::NotifyEndOfFile() {}

}  // namespace trace_processor
}  // namespace perfetto
