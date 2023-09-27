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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_

#include <string>
#include <unordered_map>

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/util/descriptors.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class CsfStreamTracker {
 public:
  explicit CsfStreamTracker(TraceProcessorContext*);

  void ParseCsfStreamEvent(protozero::ConstBytes blob);
  void ParseCsgSlotCleaned(int64_t ts, protozero::ConstBytes blob);

 private:
  void CloseSliceIfNeeded(const std::string& track_name,
                          TrackId track_id,
                          int64_t ts);

  struct ActiveEvent {
    uint64_t instr;
    uint64_t ts;
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
  };

  std::unordered_map<std::string, ActiveEvent> current_events;

  TraceProcessorContext* context_;
  const StringId csf_stream_scope_id_;
  const StringId csf_stream_desc_id_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_
