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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_RECORD_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_RECORD_H_

#include <cstdint>
#include <optional>

#include "perfetto/trace_processor/ref_counted.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/importers/perf/perf_event_attrs.h"
#include "src/trace_processor/importers/perf/perf_session.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

// Minimally parsed perf event record. Contains enough information to be able to
// send the record to the sorting stage.
class Record {
 public:
  static base::StatusOr<Record> Create(RefPtr<PerfSession> session,
                                       perf_event_header header,
                                       TraceBlobView payload);

  const uint32_t& type() const { return header_.type; }
  const TraceBlobView& payload() const { return payload_; }
  const PerfEventAttr* attr() const { return attr_; }

  protos::pbzero::Profiling::CpuMode GetCpuMode() const {
    switch (header_.misc & kPerfRecordMiscCpumodeMask) {
      case PERF_RECORD_MISC_KERNEL:
        return protos::pbzero::Profiling::MODE_KERNEL;
      case PERF_RECORD_MISC_USER:
        return protos::pbzero::Profiling::MODE_USER;
      case PERF_RECORD_MISC_HYPERVISOR:
        return protos::pbzero::Profiling::MODE_HYPERVISOR;
      case PERF_RECORD_MISC_GUEST_KERNEL:
        return protos::pbzero::Profiling::MODE_GUEST_KERNEL;
      case PERF_RECORD_MISC_GUEST_USER:
        return protos::pbzero::Profiling::MODE_GUEST_USER;
      default:
        return protos::pbzero::Profiling::MODE_UNKNOWN;
    }
  }

  bool mmap_has_build_id() const {
    return header_.misc & PERF_RECORD_MISC_MMAP_BUILD_ID;
  }

  RefPtr<PerfSession> session() const { return session_; }

  // Read the time field if present.
  // Returns false on error.
  bool ReadTime(std::optional<uint64_t>& time) const;

 private:
  Record(RefPtr<PerfSession> session,
         const PerfEventAttr* attr,
         perf_event_header header,
         TraceBlobView payload)
      : session_(std::move(session)),
        attr_(attr),
        header_(std::move(header)),
        payload_(std::move(payload)) {}

  std::optional<size_t> GetTimeOffset() const;

  RefPtr<PerfSession> session_;
  const PerfEventAttr* attr_;
  perf_event_header header_;
  TraceBlobView payload_;
};

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_RECORD_H_
