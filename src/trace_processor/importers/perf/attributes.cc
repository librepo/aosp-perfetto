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

#include "src/trace_processor/importers/perf/attributes.h"
#include <type_traits>
#include "local_perf_event.h"
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/file_header.h"
#include "src/trace_processor/importers/perf/perf_data_decoder.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {

// static
util::Status Attributes::ReadAttrWithIds(
    const TraceBlobView& blob,
    const FileHeader& file_header,
    std::vector<PerfEventAttrWithIds>& out) {
  PerfDataDecoder attrs_decoder(
      {blob.data() + file_header.attrs_section().offset,
       file_header.attrs_section().size});

  // Each entry is a perf_event_attr followed by a Section, but the size of the
  // perf_event_attr struct written in the file might not be the same as
  // sizeof(perf_event_attr) as this struct might grow over time (can be bigger
  // or smaller).
  static_assert(std::has_unique_object_representations_v<Section>);
  static constexpr size_t kSectionSize = sizeof(Section);

  if (file_header.attr_size() < kSectionSize) {
    return base::ErrStatus(
        "Invalid attr_size in file header. Expected at least %zu, found "
        "%" PRIu64,
        kSectionSize, file_header.attr_size());
  }
  const size_t attr_size = file_header.attr_size() - kSectionSize;

  std::vector<PerfEventAttrWithIds> attr_and_ids;
  attr_and_ids.resize(file_header.num_attrs());
  for (auto& entry : attr_and_ids) {
    if (!attrs_decoder.ReadPerfEventAttr(entry.attr, attr_size)) {
      return base::ErrStatus("Failed to read perf_event_attr");
    }
    if (entry.attr.size != attr_size) {
      return base::ErrStatus(
          "Invalid attr.size. Expected %zu, but found %" PRIu32, attr_size,
          entry.attr.size);
    }
    Section ids_section;
    if (!attrs_decoder.ReadSection(ids_section)) {
      return base::ErrStatus("Failed to read ids section in attrs");
    }
    if (ids_section.size % sizeof(uint64_t) != 0) {
      return base::ErrStatus("Invalid id section size: %" PRIu64,
                             ids_section.size);
    }
    entry.ids.resize(ids_section.size / sizeof(uint64_t));

    if (ids_section.end() > blob.size()) {
      return base::ErrStatus("Not enough data to read ids");
    }

    PERFETTO_CHECK(blob.size() >= ids_section.end());
    PerfDataDecoder ids_decoder(
        {blob.data() + ids_section.offset, ids_section.size});

    for (auto& id : entry.ids) {
      if (!ids_decoder.ReadInteger(id)) {
        return base::ErrStatus("Failed to read id for attr");
      }
    }
  }

  out = std::move(attr_and_ids);

  return util::OkStatus();
}

util::Status Attributes::Parse(const TraceBlobView& blob,
                               const FileHeader& file_header) {
  std::vector<PerfEventAttrWithIds> attr_and_ids;
  RETURN_IF_ERROR(ReadAttrWithIds(blob, file_header, attr_and_ids));
  return Init(std::move(attr_and_ids));
}

Attributes::Attributes() = default;
Attributes::~Attributes() = default;

util::Status Attributes::Init(std::vector<PerfEventAttrWithIds> attr_with_ids) {
  for (const auto& entry : attr_with_ids) {
    for (uint64_t id : entry.ids) {
      if (!id_mapping_.Insert(id, &entry.attr).second) {
        return base::ErrStatus(
            "Same id maps to multiple perf_event_attr: %" PRIu64, id);
      }
    }
  }

  attr_with_ids_ = std::move(attr_with_ids);
  common_sample_type_ = ComputeCommonSampleType(attr_with_ids_);

  return util::OkStatus();
}

// static
uint64_t Attributes::ComputeCommonSampleType(
    const std::vector<PerfEventAttrWithIds>& attrs) {
  // TODO(carlscab): We can perform more checks here.  Make sure attrs are not
  // incompatible with each other.
  if (attrs.empty()) {
    return 0;
  }
  uint64_t common_sample_type = std::numeric_limits<uint64_t>::max();
  for (const auto& a : attrs) {
    common_sample_type &= a.attr.sample_type;
  }
  return common_sample_type;
}

}  // namespace perf_file
}  // namespace trace_processor
}  // namespace perfetto
