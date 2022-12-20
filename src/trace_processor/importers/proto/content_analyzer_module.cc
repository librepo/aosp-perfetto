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

#include "src/trace_processor/importers/proto/content_analyzer_module.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_processor/importers/proto/content_analyzer.h"

namespace perfetto {
namespace trace_processor {

using perfetto::protos::pbzero::TracePacket;

ContentAnalyzerModule::ContentAnalyzerModule(TraceProcessorContext* context)
    : context_(context) {
  RegisterForAllFields(context_);
}

ModuleResult ContentAnalyzerModule::TokenizePacket(
    const protos::pbzero::TracePacket_Decoder&,
    TraceBlobView* packet,
    int64_t /*packet_timestamp*/,
    PacketSequenceState*,
    uint32_t field_id) {
  if (field_id == TracePacket::kTrackEventFieldNumber)
    return ModuleResult::Ignored();
  static_cast<ProtoContentAnalyzer*>(context_->content_analyzer.get())
      ->ProcessPacket(*packet);
  return ModuleResult::Ignored();
}

void ContentAnalyzerModule::NotifyEndOfFile() {
  static_cast<ProtoContentAnalyzer*>(context_->content_analyzer.get())
      ->NotifyEndOfFile();
}

}  // namespace trace_processor
}  // namespace perfetto
