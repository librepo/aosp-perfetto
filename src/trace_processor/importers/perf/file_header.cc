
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

#include "src/trace_processor/importers/perf/file_header.h"

#include <cinttypes>
#include <cstdint>

#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/perf_data_decoder.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {
namespace {
std::set<uint8_t> ExtractFeatureIds(const std::array<uint64_t, 4>& features) {
  std::set<uint8_t> feature_ids;
  uint8_t id = 0;
  static_assert(sizeof(features) * 8 - 1 <=
                std::numeric_limits<uint8_t>::max());
  for (uint64_t chunk : features) {
    for (size_t i = 0; i < sizeof(chunk) * 8; ++i) {
      if (chunk & 1) {
        feature_ids.insert(id);
      }
      chunk >>= 1;
      ++id;
    }
  }
  return feature_ids;
}
}  // namespace

// static
util::Status FileHeader::Parse(const TraceBlobView& view,
                               std::unique_ptr<FileHeader>& out) {
  std::unique_ptr<FileHeader> header(new FileHeader());
  PerfDataDecoder decoder(&view);

  ::protozero::ConstBytes magic;
  if (!decoder.ReadBytes(sizeof(kPerfMagic) - 1, magic)) {
    return util::ErrStatus("Failed to read magic");
  }

  // TODO: Check for endianess (big endian will have letters reversed);
  if (memcmp(magic.data, kPerfMagic, magic.size) != 0) {
    return util::ErrStatus("Invalid magic string");
  }

  uint64_t header_size;
  if (!decoder.ReadInteger<uint64_t>(header_size)) {
    return util::ErrStatus("Failed to perf file header");
  }
  if (header_size < kSize) {
    return util::ErrStatus("Failed to perf file header size. Expected %" PRIu64
                           ", found %" PRIu64,
                           header_size);
  }

  std::array<uint64_t, 4> features;
  if (!decoder.ReadInteger(header->attr_size_) ||
      !decoder.ReadSection(header->attrs_section_) ||
      !decoder.ReadSection(header->data_section_) ||
      !decoder.ReadSection(header->event_types_section_) ||
      !decoder.ReadInteger(features[0]) || !decoder.ReadInteger(features[1]) ||
      !decoder.ReadInteger(features[2]) || !decoder.ReadInteger(features[3])) {
    return util::ErrStatus("Failed to perf file header");
  }

  header->feature_ids_ = ExtractFeatureIds(features);

  header->feature_headers_section_ = {
      header->data_section_.end(),
      header->feature_ids_.size() * Section::kSize};

  if (header->attr_size_ == 0) {
    return util::ErrStatus("Invalid attr_size (" PRIu64
                           ") in perf file header.",
                           header->attr_size_);
  }

  if (header->attrs_section_.size % header->attr_size_ != 0) {
    return util::ErrStatus("Invalid attrs_section.size " PRIu64
                           " for attr_size " PRIu64 " in perf file header.",
                           header->attrs_section_.size, header->attr_size_);
  }

  out = std::move(header);
  return util::OkStatus();
}

FileHeader::FileHeader() = default;
FileHeader::~FileHeader() = default;

// bool PerfFileView::SeekSection(const Section& section,
//                                ::protozero::ConstBytes& out) const {
//   if (section.offset < file_offset_ ||
//       section.end() > file_offset_ + file_view_.size()) {
//     return false;
//   }
//   out.data = file_view_.data() + (section.offset - file_offset_);
//   out.size = section.size;

//   return true;
// }

}  // namespace perf_file

}  // namespace trace_processor
}  // namespace perfetto
