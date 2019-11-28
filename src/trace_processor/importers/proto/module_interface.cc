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

#include "perfetto/base/build_config.h"
#include "src/trace_processor/importers/proto/proto_importer_module.h"
#include "src/trace_processor/timestamped_trace_piece.h"
#include "src/trace_processor/trace_blob_view.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {

ModuleResult ModuleInterface::TokenizePacket(
    const protos::pbzero::TracePacket_Decoder&,
    TraceBlobView*,
    int64_t,
    PacketSequenceState*) {
  return ModuleResult::Ignored();
}

ModuleResult ModuleInterface::ParsePacket(
    const protos::pbzero::TracePacket_Decoder&,
    const TimestampedTracePiece&) {
  return ModuleResult::Ignored();
}

ModuleResult ModuleInterface::ParseTraceConfig(
    const protos::pbzero::TraceConfig_Decoder&) {
  return ModuleResult::Ignored();
}

ModuleResult ModuleInterface::ParseFtracePacket(uint32_t,
                                                const TimestampedTracePiece&) {
  return ModuleResult::Ignored();
}

ModuleInterface::~ModuleInterface() {}

}  // namespace trace_processor
}  // namespace perfetto
