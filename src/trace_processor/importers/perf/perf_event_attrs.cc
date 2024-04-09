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

#include "src/trace_processor/importers/perf/perf_event_attrs.h"

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "src/trace_processor/importers/perf/perf_data_reader.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/importers/perf/record.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {
namespace {
IdOffsets GetIdOffsets(const perf_event_attr& attr) {
  constexpr uint64_t kFlagsBeforeId = PERF_SAMPLE_IDENTIFIER | PERF_SAMPLE_IP |
                                      PERF_SAMPLE_TID | PERF_SAMPLE_TIME |
                                      PERF_SAMPLE_ADDR;
  constexpr uint64_t kFlagsAfterIdentifier =
      PERF_SAMPLE_ID | PERF_SAMPLE_STREAM_ID | PERF_SAMPLE_CPU |
      PERF_SAMPLE_IDENTIFIER;

  IdOffsets offsets;

  if (attr.sample_type & PERF_SAMPLE_IDENTIFIER) {
    offsets.id_offset_from_payload_start = 0;
  } else if (attr.sample_type & PERF_SAMPLE_ID) {
    offsets.id_offset_from_payload_start =
        static_cast<uint64_t>(
            __builtin_popcountll(attr.sample_type & kFlagsBeforeId)) *
        8u;
  }

  if (attr.sample_type & PERF_SAMPLE_IDENTIFIER) {
    offsets.id_offset_from_payload_end = 8;
  } else if (attr.sample_type & PERF_SAMPLE_ID) {
    offsets.id_offset_from_payload_end =
        static_cast<uint64_t>(
            __builtin_popcountll(attr.sample_type & kFlagsAfterIdentifier)) *
        8u;
  }

  return offsets;
}
}  // namespace

std::optional<size_t> PerfEventAttr::TimeOffsetFromEnd() const {
  if (!attr_.sample_id_all || !(attr_.sample_type & PERF_SAMPLE_TIME)) {
    return std::nullopt;
  }
  return static_cast<size_t>(__builtin_popcountll(
             attr_.sample_type &
             (PERF_SAMPLE_TIME | PERF_SAMPLE_ID | PERF_SAMPLE_STREAM_ID |
              PERF_SAMPLE_CPU | PERF_SAMPLE_IDENTIFIER))) *
         8;
}
std::optional<size_t> PerfEventAttr::TimeOffsetFromStart() const {
  if (!(attr_.sample_type & PERF_SAMPLE_TIME)) {
    return std::nullopt;
  }
  return static_cast<size_t>(__builtin_popcountll(
             attr_.sample_type &
             (PERF_SAMPLE_IDENTIFIER | PERF_SAMPLE_IP | PERF_SAMPLE_TID))) *
         8;
}

base::StatusOr<PerfEventAttrs> PerfEventAttrs::Builder::Build() {
  if (attr_with_ids_.empty()) {
    return base::ErrStatus("No perf_event_attr");
  }
  const IdOffsets id_offsets = GetIdOffsets(attr_with_ids_[0].attr);
  const bool sample_id_all = attr_with_ids_[0].attr.sample_id_all;

  std::vector<PerfEventAttr> attrs;
  attrs.reserve(attr_with_ids_.size());
  base::FlatHashMap<uint64_t, const PerfEventAttr*> attrs_by_id;
  for (const auto& entry : attr_with_ids_) {
    IdOffsets off = GetIdOffsets(entry.attr);
    if (off.id_offset_from_payload_start !=
            id_offsets.id_offset_from_payload_start ||
        // We only care about the end offset if sample_id_all is set (i.e. non
        // PERF_RECORD_SAMPLE records have an id)
        (sample_id_all && off.id_offset_from_payload_end !=
                              id_offsets.id_offset_from_payload_end)) {
      return base::ErrStatus("perf_event_attr with different id offsets");
    }

    if (sample_id_all != entry.attr.sample_id_all) {
      return base::ErrStatus(
          "perf_event_attr with different sample_id_all values");
    }

    attrs.emplace_back(entry.attr);

    for (uint64_t id : entry.ids) {
      if (!attrs_by_id.Insert(id, &attrs.back()).second) {
        return base::ErrStatus(
            "Same id maps to multiple perf_event_attr: %" PRIu64, id);
      }
    }
  }

  if (attr_with_ids_.size() > 1 &&
      (!id_offsets.id_offset_from_payload_start.has_value() ||
       (sample_id_all && !id_offsets.id_offset_from_payload_end.has_value()))) {
    return base::ErrStatus("No id offsets for multiple perf_event_attr");
  }

  return PerfEventAttrs(std::move(attrs), std::move(attrs_by_id),
                        std::move(id_offsets), sample_id_all);
}

PerfEventAttrs::PerfEventAttrs(
    std::vector<PerfEventAttr> attrs,
    base::FlatHashMap<uint64_t, const PerfEventAttr*> attrs_by_id,
    IdOffsets id_offsets,
    bool sample_id_all)
    : attrs_(std::move(attrs)),
      attrs_by_id_(std::move(attrs_by_id)),
      id_offsets_(std::move(id_offsets)),
      sample_id_all_(sample_id_all) {}

base::StatusOr<const PerfEventAttr*> PerfEventAttrs::FindAttrForRecord(
    const perf_event_header& header,
    const TraceBlobView& payload) const {
  if (attrs_.size() == 1) {
    return &attrs_.back();
  }

  if (header.type >= PERF_RECORD_USER_TYPE_START ||
      (header.type != PERF_RECORD_SAMPLE && !sample_id_all_)) {
    return nullptr;
  }

  uint64_t id;
  if (!ReadId(header, payload, id)) {
    return base::ErrStatus("Failed to read record id");
  }

  const PerfEventAttr* attr = FindAttrForId(id);
  if (!attr) {
    return base::ErrStatus("No perf_event_attr for id %" PRIu64, id);
  }

  return attr;
}

bool PerfEventAttrs::ReadId(const perf_event_header& header,
                            const TraceBlobView& payload,
                            uint64_t& id) const {
  Reader reader(payload.copy());

  if (header.type != PERF_RECORD_SAMPLE) {
    if (reader.size_left() < id_offsets_.id_offset_from_payload_end) {
      return false;
    }
    const size_t off =
        reader.size_left() - *id_offsets_.id_offset_from_payload_end;
    return reader.Skip(off) && reader.Read(id);
  }

  return reader.Skip(*id_offsets_.id_offset_from_payload_start) &&
         reader.Read(id);
}

const PerfEventAttr* PerfEventAttrs::FindAttrForId(uint64_t id) const {
  auto it = attrs_by_id_.Find(id);
  if (!it) {
    return nullptr;
  }
  return *it;
}

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto
