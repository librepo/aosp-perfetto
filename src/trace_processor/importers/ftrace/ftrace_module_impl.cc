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

#include "src/trace_processor/importers/ftrace/ftrace_module_impl.h"

#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/ftrace/ftrace_parser.h"
#include "src/trace_processor/importers/ftrace/ftrace_tokenizer.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {

using perfetto::protos::pbzero::TracePacket;

FtraceModuleImpl::FtraceModuleImpl(TraceProcessorContext* context)
    : tokenizer_(context), parser_(context) {
  RegisterForField(TracePacket::kFtraceEventsFieldNumber, context);
  RegisterForField(TracePacket::kFtraceStatsFieldNumber, context);
}

ModuleResult FtraceModuleImpl::TokenizePacket(
    const protos::pbzero::TracePacket::Decoder& decoder,
    TraceBlobView* packet,
    int64_t /*packet_timestamp*/,
    PacketSequenceState* seq_state,
    uint32_t field_id) {
  switch (field_id) {
    case TracePacket::kFtraceEventsFieldNumber: {
      auto ftrace_field = decoder.ftrace_events();
      base::StatusOr<FtraceTokenizerResult> tokenizer_result =
          tokenizer_.TokenizeFtraceBundle(
              packet->slice(ftrace_field.data, ftrace_field.size), seq_state,
              decoder.trusted_packet_sequence_id());

      if (!tokenizer_result.ok())
        return tokenizer_result.status();

      const auto& data_start = tokenizer_result->ftrace_data_start;
      if (data_start.has_value()) {  // set only by first bundle per cpu
        parser_.SetFtraceDataStartTimestamp(data_start->cpu,
                                            data_start->timestamp);
      }
      return ModuleResult::Handled();
    }

    case TracePacket::kFtraceStatsFieldNumber: {
      return parser_.ParseFtraceStats(decoder.ftrace_stats(),
                                      decoder.trusted_packet_sequence_id());
    }

    default:
      break;
  }
  return ModuleResult::Ignored();
}

}  // namespace trace_processor
}  // namespace perfetto
