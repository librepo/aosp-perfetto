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

#ifndef SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULES_IMPL_H_
#define SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULES_IMPL_H_

#include "perfetto/base/build_config.h"
#include "perfetto/trace_processor/status.h"
#include "src/trace_processor/proto_trace_modules/proto_trace_modules.h"
#include "src/trace_processor/trace_sorter.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

namespace {
// We need a base class constructor to call from ProtoTraceModules constructor
// to make the macro expansion work.
class EmptyBase {};
}  // namespace

#define PERFETTO_TP_MODULE_INSTANCE_FIELD(clazz, name, ...) clazz name;

#define PERFETTO_TP_MODULE_INSTANCE_INITIALIZER(clazz, name, ...) \
  , name(context)

#define PERFETTO_TP_MODULE_CALL_TOKENIZE_PACKET(clazz, name, ...) \
  {                                                               \
    base::Optional<util::Status> s = name.TokenizePacket(packet); \
    if (s)                                                        \
      return s;                                                   \
  }

#define PERFETTO_TP_MODULE_CALL_PARSE_PACKET(clazz, name, ...)      \
  {                                                                 \
    base::Optional<util::Status> s = name.ParsePacket(packet, ttp); \
    if (s)                                                          \
      return s;                                                     \
  }

#define PERFETTO_TP_MODULE_CALL_PARSE_FTRACE_PACKET(clazz, name, ...)  \
  {                                                                    \
    base::Optional<util::Status> s = name.ParseFtracePacket(cpu, ttp); \
    if (s)                                                             \
      return s;                                                        \
  }

// Member of TraceProcessorContext that stores the individual modules and
// implements proxy methods that call into the modules. This dispatch happens at
// compile time, so that module methods call are non-virtual and can be inlined
// by the compiler.
class ProtoTraceModules : EmptyBase {
 public:
  ProtoTraceModules(TraceProcessorContext* context)
      : EmptyBase()
            PERFETTO_TP_MODULES(PERFETTO_TP_MODULE_INSTANCE_INITIALIZER) {}

  base::Optional<util::Status> TokenizePacket(
      const protos::pbzero::TracePacket::Decoder& packet) {
    PERFETTO_TP_MODULES(PERFETTO_TP_MODULE_CALL_TOKENIZE_PACKET)
    return base::nullopt;
  }

  base::Optional<util::Status> ParsePacket(
      const protos::pbzero::TracePacket::Decoder& packet,
      const TraceSorter::TimestampedTracePiece& ttp) {
    PERFETTO_TP_MODULES(PERFETTO_TP_MODULE_CALL_PARSE_PACKET)
    return base::nullopt;
  }

  base::Optional<util::Status> ParseFtracePacket(
      uint32_t cpu,
      const TraceSorter::TimestampedTracePiece& ttp) {
    PERFETTO_TP_MODULES(PERFETTO_TP_MODULE_CALL_PARSE_FTRACE_PACKET)
    return base::nullopt;
  }

 private:
  PERFETTO_TP_MODULES(PERFETTO_TP_MODULE_INSTANCE_FIELD)
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULES_IMPL_H_
