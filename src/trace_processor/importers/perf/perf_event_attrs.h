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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_EVENT_ATTRS_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_EVENT_ATTRS_H_

#include <sys/types.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/perf_event.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

// Offsets from start and end of record payload to the id field. These offsets
// are used to determine the event_id and thus the perf_event_attr value of a
// record. During tokenization we need to determine the `sample_type` to be able
// to later parse the record. The `sample_type` is stored in the
// `perf_event_attr` structure.
struct IdOffsets {
  // To be used with PERF_SAMPLE_RECORD records
  std::optional<size_t> id_offset_from_payload_start;
  // To be used with non PERF_SAMPLE_RECORD records if `sample_id_all` is set.
  std::optional<size_t> id_offset_from_payload_end;
};

// Wrapper around a `perf_event_attr` object that add some helper methods.
class PerfEventAttr {
 public:
  explicit PerfEventAttr(perf_event_attr attr) : attr_(std::move(attr)) {}
  uint64_t sample_type() const { return attr_.sample_type; }
  uint64_t read_format() const { return attr_.read_format; }
  bool sample_id_all() const { return attr_.sample_id_all != 0; }
  std::optional<uint64_t> sample_period() const {
    return attr_.freq ? std::nullopt : std::make_optional(attr_.sample_period);
  }

  std::optional<uint64_t> sample_freq() const {
    return attr_.freq ? std::make_optional(attr_.sample_freq) : std::nullopt;
  }

  bool is_timebase() const {
    // This is what simpleperf uses for events that are not supposed to sample
    // TODO(carlscab): Determine if there is a better way to figure this out.
    return attr_.sample_period < (1ull << 62);
  }

  // Offset from the end of a record's payload to the time filed (if present).
  // To be used with non `PERF_RECORD SAMPLE` records
  std::optional<size_t> TimeOffsetFromEnd() const;

  // Offset from the start of a record's payload to the time filed (if present).
  // To be used with `PERF_RECORD SAMPLE` records
  std::optional<size_t> TimeOffsetFromStart() const;

  base::StringView GetEventName() const { return base::StringView(); }
  base::StringView GetEventUnits() const { return base::StringView(); }
  base::StringView GetEventDescription() const { return base::StringView(); }

 private:
  perf_event_attr attr_;
};

// Helper to deal with perf_event_attr instances in a perf file.
class PerfEventAttrs {
 public:
  class Builder {
   public:
    base::StatusOr<PerfEventAttrs> Build();
    Builder& AddAttrAndIds(perf_event_attr attr, std::vector<uint64_t> ids) {
      attr_with_ids_.push_back({std::move(attr), std::move(ids)});
      return *this;
    }

   private:
    struct PerfEventAttrWithIds {
      perf_event_attr attr;
      std::vector<uint64_t> ids;
    };

    std::vector<PerfEventAttrWithIds> attr_with_ids_;
  };

  const PerfEventAttr* FindAttrForId(uint64_t id) const;

  base::StatusOr<const PerfEventAttr*> FindAttrForRecord(
      const perf_event_header& header,
      const TraceBlobView& payload) const;

 private:
  PerfEventAttrs(std::vector<PerfEventAttr> attrs,
                 base::FlatHashMap<uint64_t, const PerfEventAttr*> attrs_by_id,
                 IdOffsets id_offsets,
                 bool sample_id_all);

  bool ReadId(const perf_event_header& header,
              const TraceBlobView& payload,
              uint64_t& id) const;

  const std::vector<PerfEventAttr> attrs_;
  base::FlatHashMap<uint64_t, const PerfEventAttr*> attrs_by_id_;
  IdOffsets id_offsets_;
  bool sample_id_all_;
};

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_EVENT_ATTRS_H_
