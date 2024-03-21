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

#include "src/trace_processor/importers/proto/winscope/winscope_module.h"
#include "protos/perfetto/trace/android/winscope_trace_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {

using perfetto::protos::pbzero::TracePacket;
using perfetto::protos::pbzero::WinscopeTracePacket;

WinscopeModule::WinscopeModule(TraceProcessorContext* context)
    : inputmethod_clients_parser_(context),
      inputmethod_manager_service_parser_(context),
      inputmethod_service_parser_(context),
      surfaceflinger_layers_parser_(context),
      surfaceflinger_transactions_parser_(context),
      shell_transitions_parser_(context),
      protolog_parser_(context) {
  RegisterForField(WinscopeTracePacket::kInputmethodClientsFieldNumber,
                   context);
  RegisterForField(WinscopeTracePacket::kInputmethodManagerServiceFieldNumber,
                   context);
  RegisterForField(WinscopeTracePacket::kInputmethodServiceFieldNumber,
                   context);
  RegisterForField(
      WinscopeTracePacket::kSurfaceflingerLayersSnapshotFieldNumber, context);
  RegisterForField(WinscopeTracePacket::kSurfaceflingerTransactionsFieldNumber,
                   context);
  RegisterForField(WinscopeTracePacket::kShellTransitionFieldNumber, context);
  RegisterForField(WinscopeTracePacket::kShellHandlerMappingsFieldNumber,
                   context);
  RegisterForField(WinscopeTracePacket::kProtologMessageFieldNumber, context);
  RegisterForField(WinscopeTracePacket::kProtologViewerConfigFieldNumber,
                   context);
}

void WinscopeModule::ParseTracePacketData(const TracePacket::Decoder& decoder,
                                          int64_t timestamp,
                                          const TracePacketData& data,
                                          uint32_t field_id) {
  switch (field_id) {
    case WinscopeTracePacket::kInputmethodClientsFieldNumber:
      inputmethod_clients_parser_.Parse(
          timestamp,
          decoder.at<WinscopeTracePacket::kInputmethodClientsFieldNumber>()
              .as_bytes());
      return;
    case WinscopeTracePacket::kInputmethodManagerServiceFieldNumber:
      inputmethod_manager_service_parser_.Parse(
          timestamp,
          decoder
              .at<WinscopeTracePacket::kInputmethodManagerServiceFieldNumber>()
              .as_bytes());
      return;
    case WinscopeTracePacket::kInputmethodServiceFieldNumber:
      inputmethod_service_parser_.Parse(
          timestamp,
          decoder.at<WinscopeTracePacket::kInputmethodServiceFieldNumber>()
              .as_bytes());
      return;
    case WinscopeTracePacket::kSurfaceflingerLayersSnapshotFieldNumber:
      surfaceflinger_layers_parser_.Parse(
          timestamp, decoder
                         .at<WinscopeTracePacket::
                                 kSurfaceflingerLayersSnapshotFieldNumber>()
                         .as_bytes());
      return;
    case WinscopeTracePacket::kSurfaceflingerTransactionsFieldNumber:
      surfaceflinger_transactions_parser_.Parse(
          timestamp,
          decoder
              .at<WinscopeTracePacket::kSurfaceflingerTransactionsFieldNumber>()
              .as_bytes());
      return;
    case WinscopeTracePacket::kShellTransitionFieldNumber:
      shell_transitions_parser_.ParseTransition(
          decoder.at<WinscopeTracePacket::kShellTransitionFieldNumber>()
              .as_bytes());
      return;
    case WinscopeTracePacket::kShellHandlerMappingsFieldNumber:
      shell_transitions_parser_.ParseHandlerMappings(
          decoder.at<WinscopeTracePacket::kShellHandlerMappingsFieldNumber>()
              .as_bytes());
      return;
    case WinscopeTracePacket::kProtologMessageFieldNumber:
      protolog_parser_.ParseProtoLogMessage(
          data.sequence_state.get(),
          decoder.at<WinscopeTracePacket::kProtologMessageFieldNumber>()
              .as_bytes(),
          timestamp);
      return;
    case WinscopeTracePacket::kProtologViewerConfigFieldNumber:
      protolog_parser_.ParseProtoLogViewerConfig(
          decoder.at<WinscopeTracePacket::kProtologViewerConfigFieldNumber>()
              .as_bytes());
      return;
  }
}

}  // namespace trace_processor
}  // namespace perfetto
