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

#ifndef SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_FTRACE_MODULE_H_
#define SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_FTRACE_MODULE_H_

#include "perfetto/base/build_config.h"
#include "src/trace_processor/proto_trace_modules/proto_trace_module.h"

namespace perfetto {
namespace trace_processor {

class FtraceModule : public ProtoTraceModuleBase<static_cast<bool>(
                         PERFETTO_BUILDFLAG(PERFETTO_TP_FTRACE))> {
 public:
  FtraceModule(TraceProcessorContext* context)
      : ProtoTraceModuleBase(context) {}

  base::Optional<util::Status> TokenizePacket(
      const protos::pbzero::TracePacket::Decoder&) {
    // TODO(eseckler): implement.
    return base::nullopt;
  }

  base::Optional<util::Status> ParsePacket(
      const protos::pbzero::TracePacket::Decoder&,
      const TimestampedTracePiece&) {
    // TODO(eseckler): implement.
    return base::nullopt;
  }

  base::Optional<util::Status> ParseFtracePacket(uint32_t /*cpu*/,
                                                 const TimestampedTracePiece&) {
    // TODO(eseckler): implement.
    return base::nullopt;
  }
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_FTRACE_MODULE_H_
