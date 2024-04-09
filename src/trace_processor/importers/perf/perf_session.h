/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_SESSION_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_SESSION_H_

#include <cstdint>

#include "perfetto/trace_processor/ref_counted.h"
#include "src/trace_processor/importers/perf/perf_event_attrs.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

struct Sample;

// All records contained in the same perf file share a perf session instance.
class PerfSession : public RefCounted {
 public:
  static RefPtr<PerfSession> Create(TraceProcessorContext* context,
                                    PerfEventAttrs attrs) {
    return RefPtr<PerfSession>(new PerfSession(context, std::move(attrs)));
  }
  const PerfEventAttrs& attrs() const { return attrs_; }

  uint32_t id() const { return id_; }

 private:
  PerfSession(TraceProcessorContext* context, PerfEventAttrs attrs);

  TraceProcessorContext* const context_;
  const uint32_t id_;
  PerfEventAttrs attrs_;
};

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_SESSION_H_
