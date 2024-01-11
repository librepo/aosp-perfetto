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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_ETW_ETW_TOKENIZER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_ETW_ETW_TOKENIZER_H_

#include <optional>

#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/trace/etw/etw_event_bundle.pbzero.h"

namespace perfetto {
namespace trace_processor {

class PacketSequenceState;

class EtwTokenizer {
 public:
  explicit EtwTokenizer(TraceProcessorContext* context) : context_(context) {}

  base::Status TokenizeEtwBundle(TraceBlobView bundle, PacketSequenceState*);

 private:
  void TokenizeEtwEvent(uint32_t cpu,
                        TraceBlobView event,
                        PacketSequenceState* state);

  void TokenizeEtwSchedSwitch(
      uint32_t cpu,
      ClockTracker::ClockId,
      const protos::pbzero::EtwTraceEventBundle::Decoder& compact,
      const std::vector<StringId>& string_table);
  void TokenizeEtwSchedWaking(
      uint32_t cpu,
      ClockTracker::ClockId,
      const protos::pbzero::EtwTraceEventBundle::Decoder& compact,
      const std::vector<StringId>& string_table);

  void HandleEtwClockSnapshot(int64_t etw_ts,
                              int64_t boot_ts,
                              uint32_t packet_sequence_id);

  void DlogWithLimit(base::Status status) {
    static std::atomic<uint32_t> dlog_count(0);
    if (dlog_count++ < 10)
      PERFETTO_DLOG("%s", status.c_message());
  }

  int64_t latest_etw_clock_snapshot_ts_ = 0;
  TraceProcessorContext* context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_ETW_ETW_TOKENIZER_H_
