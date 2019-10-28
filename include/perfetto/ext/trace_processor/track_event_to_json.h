/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_TRACK_EVENT_TO_JSON_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_TRACK_EVENT_TO_JSON_H_

#include <stdio.h>

#include <functional>

#include "perfetto/base/export.h"
#include "perfetto/ext/trace_processor/export_json.h"
#include "perfetto/ext/tracing/core/trace_packet.h"
#include "perfetto/trace_processor/basic_types.h"
#include "perfetto/trace_processor/status.h"

namespace perfetto {
namespace trace_processor {

class ProtoTraceTokenizer;
class TraceProcessor;
class TraceProcessorContext;

namespace json {

// Public for Chrome. Converts a the trace given as sequence of TracePackets to
// json, applying argument, metadata and label filtering.
class PERFETTO_EXPORT TrackEventToJson {
 public:
  TrackEventToJson(const Config& config);
  ~TrackEventToJson();

  util::Status ParsePackets(std::vector<TracePacket> packets);
  void NotifyEndOfFile();

  util::Status ExportJson(OutputWriter*,
                          ArgumentFilterPredicate = nullptr,
                          MetadataFilterPredicate = nullptr,
                          LabelFilterPredicate = nullptr);

 private:
  std::unique_ptr<TraceProcessorContext> context_;
  ProtoTraceTokenizer* tokenizer_ = nullptr;  // owned by |context_|.
  bool unrecoverable_parse_error_ = false;
};

}  // namespace json
}  // namespace trace_processor
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_TRACK_EVENT_TO_JSON_H_
