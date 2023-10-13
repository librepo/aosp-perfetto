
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

#include "src/trace_processor/importers/perf/perf_data_reader.h"
#include <linux/perf_event.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/attributes.h"
#include "src/trace_processor/importers/perf/features.h"
#include "src/trace_processor/importers/perf/file_header.h"
#include "src/trace_processor/importers/perf/perf_data_decoder.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {
using perf_file::FeatureBuildId;
using perf_file::FeatureEventDescription;
using perf_file::FeatureId;
using perf_file::ParseFeatureSimpleperfFile2;
using perf_file::SimpleperfMetaInfo;
}  // namespace

PerfDataReader::PerfDataReader(TraceProcessorContext* context)
    : context_(context) {
  PERFETTO_CHECK(context_);
}
PerfDataReader::~PerfDataReader() = default;

util::Status PerfDataReader::Parse(TraceBlobView blob) {
  if (state_ == State::kUninitialized) {
    RETURN_IF_ERROR(Init(blob));
  }

  while (blob.size() != 0 && state_ != State::kDone) {
    std::cout << "GetCurrentSection " << GetCurrentSection().offset << " "
              << GetCurrentSection().size << std::endl;
    if (NeedsSeek()) {
      std::cout << "Needs Seek" << std::endl;
      size_t prev_size = blob.size();
      blob = Seek(std::move(blob));
      // Make sure we are making progress
      PERFETTO_CHECK(!NeedsSeek() || blob.size() < prev_size);
      continue;
    }

    PERFETTO_CHECK(GetCurrentSection().end() >= current_file_offset_);
    size_t bytes_left_in_section =
        GetCurrentSection().end() - current_file_offset_;
    PERFETTO_CHECK(bytes_left_in_section != 0);

    TraceBlobView current_chunk;

    if (bytes_left_in_section >= blob.size()) {
      current_file_offset_ += blob.size();
      current_chunk = std::move(blob);
      blob = TraceBlobView();
    } else {
      current_chunk = blob.slice_off(0, bytes_left_in_section);
      blob = blob.slice_off(bytes_left_in_section,
                            blob.size() - bytes_left_in_section);
    }

    bool is_last = bytes_left_in_section == current_chunk.size();

    std::cout << "State " << static_cast<int>(state_) << std::endl;
    std::cout << "current_file_offset_ " << current_file_offset_ << std::endl;
    std::cout << "current_chunk.size " << current_chunk.size() << std::endl;
    switch (state_) {
      case State::kUninitialized:
        PERFETTO_CHECK(false);
        break;
      case State::kParsingRecords:
        RETURN_IF_ERROR(ParseRecords(std::move(current_chunk), is_last));
        break;
      case State::kParsingFeatureSections:
        RETURN_IF_ERROR(
            ParseFeatureSections(std::move(current_chunk), is_last));
        break;
      case State::kParsingFeatures:
        RETURN_IF_ERROR(ParseFeatures(std::move(current_chunk), is_last));
        break;
      case State::kDone:
        PERFETTO_CHECK(false);
    }

    current_file_offset_ += current_chunk.size();
  }

  if (state_ != State::kDone) {
    return base::ErrStatus("Parsing error");
  }

  return util::OkStatus();
}

void PerfDataReader::NotifyEndOfFile() {
  context_->perf_tracker->Finalize();
}

TraceBlobView PerfDataReader::Seek(TraceBlobView blob) {
  size_t seek_pos = GetCurrentSection().offset;
  PERFETTO_CHECK(current_file_offset_ < seek_pos);

  size_t blob_start = current_file_offset_;
  size_t blob_end = blob_start + blob.size();

  if (seek_pos >= blob_end) {
    return TraceBlobView();
  }

  size_t data_offset = seek_pos - current_file_offset_;
  PERFETTO_CHECK(data_offset < blob.size());

  current_file_offset_ += data_offset;
  return blob.slice_off(data_offset, blob.size() - data_offset);
}

perf_file::Section PerfDataReader::GetCurrentSection() const {
  switch (state_) {
    case State::kParsingRecords:
      return header_->data_section();
    case State::kParsingFeatureSections:
      return header_->feature_headers_section();
    case State::kParsingFeatures:
      return GetFeaturePayloadSection();
    case State::kDone:
    case State::kUninitialized:
      PERFETTO_CHECK(false);
  }
}

perf_file::Section PerfDataReader::GetFeaturePayloadSection() const {
  PERFETTO_CHECK(!feature_sections_.empty());
  size_t start = std::numeric_limits<size_t>::max();
  size_t end = 0;

  for (const auto& section : feature_sections_) {
    start = std::min(start, section.second.offset);
    end = std::max(end, section.second.end());
  }

  PERFETTO_CHECK(end > start);
  return {start, end - start};
}

util::Status PerfDataReader::Init(const TraceBlobView& blob) {
  PERFETTO_CHECK(state_ == State::kUninitialized);
  RETURN_IF_ERROR(perf_file::FileHeader::Parse(blob, header_));
  attributes_.Parse(blob, *header_);
  state_ = State::kParsingRecords;
  return base::OkStatus();
}

util::Status PerfDataReader::ParseRecords(TraceBlobView blob, bool is_last) {
  PERFETTO_CHECK(state_ == State::kParsingRecords);
  static_assert(std::has_unique_object_representations_v<perf_event_header>);
  perf_event_header header;
  PerfDataDecoder decoder(&blob);
  while (true) {
    if (inflight_header_) {
      header = *inflight_header_;
      inflight_header_.reset();
    } else if (!inflight_bytes_.empty()) {
      PERFETTO_CHECK(inflight_bytes_.size() < sizeof(perf_event_header));
      decoder.AppendBytes(sizeof(perf_event_header) - inflight_bytes_.size(),
                          inflight_bytes_);
      PerfDataDecoder header_decoder(
          {inflight_bytes_.data(), inflight_bytes_.size()});
      PERFETTO_CHECK(header_decoder.ReadPerfEventHeader(header));
      inflight_bytes_.clear();
    } else if (!decoder.ReadPerfEventHeader(header)) {
      decoder.ConsumeAll(inflight_bytes_);
      break;
    }

    if (header.size < sizeof(perf_event_header)) {
      return base::ErrStatus("Invalid perf_event_header.size: %" PRIu16,
                             header.size);
    }

    const uint16_t payload_size = header.size - sizeof(perf_event_header);
    ::protozero::ConstBytes payload;

    if (!inflight_bytes_.empty()) {
      PERFETTO_CHECK(inflight_bytes_.size() < payload_size);
      decoder.AppendBytes(payload_size - inflight_bytes_.size(),
                          inflight_bytes_);
      RETURN_IF_ERROR(record_tokenizer_.ParseRecord(
          {header, {inflight_bytes_.data(), inflight_bytes_.size()}}));
      inflight_bytes_.clear();
    } else if (!decoder.ReadBytes(payload_size, payload)) {
      inflight_header_ = header;
      decoder.ConsumeAll(inflight_bytes_);
      break;
    } else {
      RETURN_IF_ERROR(record_tokenizer_.ParseRecord({header, payload}));
    }
  }

  if (is_last) {
    state_ = State::kParsingFeatureSections;
  }

  return util::OkStatus();
}

util::Status PerfDataReader::ParseFeatureSections(TraceBlobView blob,
                                                  bool is_last) {
  PERFETTO_CHECK(state_ == State::kParsingFeatureSections);
  PerfDataDecoder decoder(&blob);
  while (true) {
    perf_file::Section section;

    if (!inflight_bytes_.empty()) {
      PERFETTO_CHECK(inflight_bytes_.size() < perf_file::Section::kSize);
      decoder.AppendBytes(perf_file::Section::kSize - inflight_bytes_.size(),
                          inflight_bytes_);
      PerfDataDecoder section_decoder(
          {inflight_bytes_.data(), inflight_bytes_.size()});
      PERFETTO_CHECK(section_decoder.ReadSection(section));
      inflight_bytes_.clear();
    } else if (!decoder.ReadSection(section)) {
      decoder.ConsumeAll(inflight_bytes_);
      break;
    }
    std::cout << "FEatureSection: " << section.size << std::endl;
    feature_sections_.emplace_back(0, section);
  }

  if (!is_last) {
    return util::OkStatus();
  }

  if (feature_sections_.size() != header_->feature_ids().size()) {
    return base::ErrStatus(
        "Invalid number of feature sections. Expected %zu but found %zu",
        header_->feature_ids().size(), feature_sections_.size());
  }
  auto feature_id = header_->feature_ids().begin();
  for (auto& entry : feature_sections_) {
    std::cout << static_cast<int>(*feature_id) << std::endl;
    entry.first = *feature_id;
    ++feature_id;
  }

  std::sort(feature_sections_.begin(), feature_sections_.end(),
            [](const std::pair<uint8_t, perf_file::Section>& lhs,
               const std::pair<uint8_t, perf_file::Section>& rhs) {
              return lhs.second.offset < rhs.second.offset;
            });

  if (!feature_sections_.empty()) {
    state_ = State::kParsingFeatures;
    current_feature_ = 0;
  } else {
    state_ = State::kDone;
  }

  return util::OkStatus();
}

util::Status PerfDataReader::ParseFeatures(TraceBlobView blob, bool is_last) {
  PERFETTO_CHECK(state_ == State::kParsingFeatures);
  PERFETTO_CHECK(current_feature_);
  PerfDataDecoder decoder(&blob);
  while (*current_feature_ < feature_sections_.size()) {
    size_t available_bytes = inflight_bytes_.size() + decoder.bytes_left();
    size_t needed_bytes = feature_sections_[*current_feature_].second.size;
    std::cout << "available_bytes: " << available_bytes << " needed_bytes "
              << needed_bytes << " is_last " << (is_last ? "true" : "false")
              << std::endl;
    if (available_bytes < needed_bytes) {
      decoder.ConsumeAll(inflight_bytes_);
      break;
    }

    ::protozero::ConstBytes data;
    if (inflight_bytes_.empty()) {
      PERFETTO_CHECK(decoder.ReadBytes(needed_bytes, data));
    } else {
      PERFETTO_CHECK(
          decoder.AppendBytes(needed_bytes - available_bytes, inflight_bytes_));
      data = {inflight_bytes_.data(), inflight_bytes_.size()};
    }

    RETURN_IF_ERROR(
        ParseFeature(feature_sections_[*current_feature_].first, data));
    ++*current_feature_;
  }

  PERFETTO_CHECK(decoder.bytes_left() == 0);

  if (is_last) {
    PERFETTO_CHECK(*current_feature_ == feature_sections_.size());
    state_ = State::kDone;
  }

  return util::OkStatus();
}

util::Status PerfDataReader::ParseFeature(uint8_t feature_id,
                                          ::protozero::ConstBytes bytes) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wswitch-enum"
  switch (static_cast<FeatureId>(feature_id)) {
#pragma clang diagnostic pop
    case FeatureId::kEventDesc: {
      std::vector<FeatureEventDescription> descs;
      RETURN_IF_ERROR(FeatureEventDescription::Parse(bytes, descs));
      context_->perf_tracker->AddEventDescriptions(attributes_,
                                                   std::move(descs));
      break;
    }

    case FeatureId::kBuildId: {
      std::vector<FeatureBuildId> build_ids;
      RETURN_IF_ERROR(FeatureBuildId::Parse(bytes, build_ids));
      mapping_tracker_.AddBuildIds(build_ids);
      break;
    }
    case FeatureId::kSimpleperfMetaInfo: {
      SimpleperfMetaInfo meta_info;
      RETURN_IF_ERROR(SimpleperfMetaInfo::Parse(bytes, meta_info));
      context_->perf_tracker->AddEventTypeInfo(attributes_,
                                               std::move(meta_info));
      break;
    }
    case FeatureId::kSimpleperfFile2: {
      RETURN_IF_ERROR(ParseFeatureSimpleperfFile2(
          bytes, [&](::protozero::ConstBytes bytes) {
            protos::pbzero::SimpleperfFile::Entry::Decoder entry(bytes);
            context_->perf_tracker->AddSymbols(entry);
            return util::OkStatus();
          }));

      break;
    }
    default:
      PERFETTO_ELOG("Unknown feature with id %" PRIu8, feature_id);
  }

  return util::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
