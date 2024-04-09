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

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

#include "perfetto/base/flat_set.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/public/compiler.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/perf/attrs_section_reader.h"
#include "src/trace_processor/importers/perf/perf_data_reader.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/importers/perf/perf_event_attrs.h"
#include "src/trace_processor/importers/perf/perf_file.h"
#include "src/trace_processor/importers/perf/perf_session.h"
#include "src/trace_processor/importers/perf/record.h"
#include "src/trace_processor/sorter/trace_sorter.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/util/status_macros.h"

#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {
namespace {

void AddIds(uint8_t id_offset,
            uint64_t flags,
            base::FlatSet<uint8_t>& feature_ids) {
  for (size_t i = 0; i < sizeof(flags) * 8; ++i) {
    if (flags & 1) {
      feature_ids.insert(id_offset);
    }
    flags >>= 1;
    ++id_offset;
  }
}

base::FlatSet<uint8_t> ExtractFeatureIds(const uint64_t& flags,
                                         const uint64_t (&flags1)[3]) {
  base::FlatSet<uint8_t> feature_ids;
  AddIds(0, flags, feature_ids);
  AddIds(64, flags1[0], feature_ids);
  AddIds(128, flags1[1], feature_ids);
  AddIds(192, flags1[2], feature_ids);
  return feature_ids;
}

}  // namespace

PerfDataTokenizer::PerfDataTokenizer(TraceProcessorContext* ctx)
    : context_(ctx) {}

PerfDataTokenizer::~PerfDataTokenizer() = default;

// A normal perf.data consts of:
// [ header ]
// [ attr section ]
// [ data section ]
// [ optional feature sections ]
//
// Where each "attr" describes one event type recorded in the file.
//
// Most file format documentation is outdated or misleading, instead see
// perf_session__do_write_header() in linux/tools/perf/util/header.c.
base::Status PerfDataTokenizer::Parse(TraceBlobView blob) {
  buffer_.Append(std::move(blob));

  base::StatusOr<ParsingResult> result = ParsingResult::Success;
  while (result.ok() && result.value() == ParsingResult::Success &&
         buffer_.size() != 0) {
    switch (parsing_state_) {
      case ParsingState::kHeader:
        result = ParseHeader();
        break;

      case ParsingState::kAttrs:
        result = ParseAttrs();
        break;

      case ParsingState::kRecords:
        result = ParseRecords();
        break;

      case ParsingState::kFeatures:
        result = ParseFeatures();
        break;

      case ParsingState::kFeatureSections:
        result = ParseFeatureSections();
        break;

      case ParsingState::kDone:
        result = base::ErrStatus("Unexpected data");
    }
  }
  return result.status();
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseHeader() {
  PerfFile::Section section{0, sizeof(PerfFile::Header)};
  // We dropped too much data!
  PERFETTO_DCHECK(buffer_.file_offset() <= section.offset);
  if (!buffer_.HasDataForSection(section)) {
    return ParsingResult::NoSpace;
  }
  PERFETTO_CHECK(Reader(buffer_.FlatSliceSection(section)).Read(header_));
  buffer_.PopFront(section.size);

  // TODO: Check for endianess (big endian will have letters reversed);
  if (memcmp(header_.magic, PerfFile::kPerfMagic,
             sizeof(PerfFile::kPerfMagic)) != 0) {
    return util::ErrStatus("Invalid magic string");
  }

  if (header_.size != sizeof(PerfFile::Header)) {
    return util::ErrStatus("Failed to perf file header size. Expected %" PRIu64
                           ", found %zu",
                           sizeof(PerfFile::Header));
  }

  feature_ids_ = ExtractFeatureIds(header_.flags, header_.flags1);
  feature_headers_section_ = {header_.data.end(),
                              feature_ids_.size() * sizeof(PerfFile::Section)};
  context_->clock_tracker->SetTraceTimeClock(
      protos::pbzero::ClockSnapshot::Clock::MONOTONIC);
  parsing_state_ = ParsingState::kAttrs;
  return ParsingResult::Success;
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseAttrs() {
  // We dropped too much data!
  PERFETTO_DCHECK(buffer_.file_offset() <= header_.attrs.offset);
  if (!buffer_.HasDataForSection(header_.attrs)) {
    return ParsingResult::NoSpace;
  }

  base::StatusOr<AttrsSectionReader> attr_reader = AttrsSectionReader::Create(
      header_, buffer_.FlatSliceSection(header_.attrs));
  if (!attr_reader.ok()) {
    return attr_reader.status();
  }
  PerfEventAttrs::Builder builder;
  while (attr_reader->HasMore()) {
    PerfFile::AttrsEntry entry;
    RETURN_IF_ERROR(attr_reader->ReadNext(entry));

    if (entry.ids.size % sizeof(uint64_t) != 0) {
      return base::ErrStatus("Invalid id section size: %" PRIu64,
                             entry.ids.size);
    }

    // We dropped too much data!
    PERFETTO_DCHECK(buffer_.file_offset() <= entry.ids.offset);
    if (!buffer_.HasDataForSection(entry.ids)) {
      return ParsingResult::NoSpace;
    }

    std::vector<uint64_t> ids;
    ids.resize(entry.ids.size / sizeof(uint64_t));
    PERFETTO_CHECK(Reader(buffer_.FlatSliceSection(entry.ids)).ReadVector(ids));

    builder.AddAttrAndIds(entry.attr, std::move(ids));
  }

  auto attrs = builder.Build();
  if (!attrs.ok()) {
    return attrs.status();
  }

  session_ = PerfSession::Create(context_, std::move(*attrs));

  parsing_state_ = ParsingState::kRecords;
  return ParsingResult::Success;
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseRecords() {
  if (buffer_.file_offset() < header_.data.offset) {
    size_t skip = header_.data.offset - buffer_.file_offset();
    if (buffer_.size() < skip) {
      buffer_.PopFront(buffer_.size());
      return ParsingResult::NoSpace;
    }
    buffer_.PopFront(skip);
  }

  while (buffer_.file_offset() < header_.data.end()) {
    perf_event_header header;
    PerfFile::Section header_section{buffer_.file_offset(), sizeof(header)};
    // We dropped too much data!
    PERFETTO_DCHECK(buffer_.file_offset() <= header_section.offset);
    if (!buffer_.HasDataForSection(header_section)) {
      return ParsingResult::NoSpace;
    }
    PERFETTO_CHECK(
        Reader(buffer_.FlatSliceSection(header_section)).Read(header));

    if (header.size < sizeof(header)) {
      return base::ErrStatus("Invalid record size: %" PRIu16, header.size);
    }

    PerfFile::Section payload_section{header_section.end(),
                                      header.size - header_section.size};
    // We dropped too much data!
    PERFETTO_DCHECK(buffer_.file_offset() <= payload_section.offset);
    if (!buffer_.HasDataForSection(payload_section)) {
      return ParsingResult::NoSpace;
    }
    base::StatusOr<Record> record = Record::Create(
        session_, header, buffer_.FlatSliceSection(payload_section));
    buffer_.PopFront(header.size);

    if (!record.ok()) {
      context_->storage->IncrementStats(stats::perf_record_skipped);
      continue;
    }

    if (!PushRecord(std::move(*record)).ok()) {
      context_->storage->IncrementStats(stats::perf_record_skipped);
      continue;
    }
  }

  parsing_state_ = ParsingState::kFeatureSections;
  return ParsingResult::Success;
}

base::StatusOr<int64_t> PerfDataTokenizer::ToTraceTimestamp(
    std::optional<uint64_t> time) {
  base::StatusOr<int64_t> trace_ts =
      time.has_value()
          ? context_->clock_tracker->ToTraceTime(
                protos::pbzero::ClockSnapshot::Clock::MONOTONIC,
                static_cast<int64_t>(*time))
          : std::max(latest_timestamp_, context_->sorter->max_timestamp());

  if (PERFETTO_LIKELY(trace_ts.ok())) {
    latest_timestamp_ = std::max(latest_timestamp_, *trace_ts);
  }

  return trace_ts;
}

base::Status PerfDataTokenizer::PushRecord(Record record) {
  std::optional<uint64_t> time;
  if (!record.ReadTime(time)) {
    return base::ErrStatus("Failed to read time from record");
  }

  base::StatusOr<int64_t> trace_ts = ToTraceTimestamp(time);
  if (!trace_ts.ok()) {
    return trace_ts.status();
  }

  switch (record.type()) {
    case PERF_RECORD_AUXTRACE_INFO:
    case PERF_RECORD_AUXTRACE:
    case PERF_RECORD_AUX:
      break;
    default:
      context_->sorter->PushPerfRecord(*trace_ts, std::move(record));
      break;
  }

  return base::OkStatus();
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseFeatureSections() {
  PERFETTO_CHECK(buffer_.file_offset() == header_.data.end());
  if (!buffer_.HasDataForSection(feature_headers_section_)) {
    return ParsingResult::NoSpace;
  }

  Reader reader(buffer_.FlatSliceSection(feature_headers_section_));
  for (auto feature_id : feature_ids_) {
    feature_sections_.emplace_back(std::piecewise_construct,
                                   std::forward_as_tuple(feature_id),
                                   std::forward_as_tuple());
    PERFETTO_CHECK(reader.Read(feature_sections_.back().second));
  }

  std::sort(feature_sections_.begin(), feature_sections_.end(),
            [](const std::pair<uint8_t, PerfFile::Section>& lhs,
               const std::pair<uint8_t, PerfFile::Section>& rhs) {
              return lhs.second.offset > rhs.second.offset;
            });

  buffer_.PopFront(feature_headers_section_.size);
  parsing_state_ =
      feature_sections_.empty() ? ParsingState::kDone : ParsingState::kFeatures;
  return ParsingResult::Success;
}

base::StatusOr<PerfDataTokenizer::ParsingResult>
PerfDataTokenizer::ParseFeatures() {
  while (!feature_sections_.empty()) {
    const auto feature_id = feature_sections_.back().first;
    const auto& section = feature_sections_.back().second;
    // We dropped too much data!
    PERFETTO_DCHECK(buffer_.file_offset() <= section.offset);
    if (!buffer_.HasDataForSection(section)) {
      return ParsingResult::NoSpace;
    }

    RETURN_IF_ERROR(
        ParseFeature(feature_id, buffer_.FlatSliceSection(section)));
    buffer_.PopFront(section.size);
    feature_sections_.pop_back();
  }

  parsing_state_ = ParsingState::kDone;
  return ParsingResult::Success;
}

base::Status PerfDataTokenizer::ParseFeature(uint8_t, TraceBlobView) {
  return base::OkStatus();
}

void PerfDataTokenizer::NotifyEndOfFile() {}

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto
