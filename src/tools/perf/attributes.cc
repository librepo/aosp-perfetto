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

#include "src/tools/perf/attributes.h"

#include <algorithm>
#include <cinttypes>
#include <type_traits>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "src/tools/perf/perf_file_constants.h"
#include "src/tools/perf/perf_file_reader.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace tools {
namespace perf {

base::Status Attributes::Parse(PerfFileReader& reader) {
  auto attrs = ReadAttrWithIds(reader);
  if (!attrs.ok()) {
    return attrs.status();
  }

  attr_with_ids_ = std::move(*attrs);

  for (const auto& a : attr_with_ids_) {
    for (uint64_t id : a.ids) {
      if (!id_mapping_.insert({id, &a.attr}).second) {
        return base::ErrStatus(
            "Same id maps to multiple perf_event_attr: %" PRIu64, id);
      }
    }
    attrs_.insert(&a.attr);
  }

  common_sample_type_ = ComputeCommonSampleType(attr_with_ids_);

  return base::OkStatus();
}

// static
base::StatusOr<std::vector<Attributes::PerfEventAttrWithIds>>
Attributes::ReadAttrWithIds(PerfFileReader& reader) {
  reader.Seek(reader.header().attrs_section);
  const size_t num_attrs = reader.header().num_attrs();

  // Each entry is a perf_event_attr followed by a Section, but the size of the
  // perf_event_attr struct written in the file might not be the same as
  // sizeof(perf_event_attr) as this struct might grow over time (can be bigger
  // or smaller).
  if (reader.header().attr_size < sizeof(bin::Section)) {
    return base::ErrStatus("Invalid attr_size in file header: %" PRIu64,
                           reader.header().attr_size);
  }
  const size_t attr_size = reader.header().attr_size - sizeof(bin::Section);

  std::vector<PerfEventAttrWithIds> attr_and_ids;
  std::vector<bin::Section> sections;
  attr_and_ids.reserve(num_attrs);
  sections.reserve(num_attrs);
  for (size_t i = 0; i < num_attrs; ++i) {
    auto& entry = attr_and_ids.emplace_back();
    perf_event_attr& attr = entry.attr;
    bin::Section& section = sections.emplace_back();
    RETURN_IF_ERROR(reader.ReadPerfEventAttr(attr, attr_size));
    RETURN_IF_ERROR(reader.ReadValue(section));
  }

  for (size_t i = 0; i < num_attrs; ++i) {
    std::vector<uint64_t>& ids = attr_and_ids[i].ids;
    const bin::Section& section = sections[i];
    RETURN_IF_ERROR(reader.Seek(section));
    if (section.size % sizeof(uint64_t) != 0) {
      return base::ErrStatus("Invalid id section size: %" PRIu64, section.size);
    }
    ids.resize(section.size / sizeof(uint64_t));
    RETURN_IF_ERROR(reader.ReadVector(ids));
  }

  return std::move(attr_and_ids);
}

// static
uint64_t Attributes::ComputeCommonSampleType(
    const std::vector<PerfEventAttrWithIds>& attrs) {
  if (attrs.empty()) {
    return 0;
  }
  uint64_t common_sample_type = std::numeric_limits<uint64_t>::max();
  for (const auto& a : attrs) {
    common_sample_type &= a.attr.sample_type;
  }
  return common_sample_type;
}

void Attributes::FillProto(protos::PerfFile& file) const {
  for (const auto& a : attr_with_ids_) {
    protos::PerfEventAttrWithIds* attr = file.add_attr();
    bin::FillProto(a.attr, *attr->mutable_attr());
    for (uint64_t id : a.ids) {
      attr->add_id(id);
    }
  }
}

}  // namespace perf
}  // namespace tools
}  // namespace perfetto
