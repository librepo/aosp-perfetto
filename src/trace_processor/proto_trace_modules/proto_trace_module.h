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

#ifndef SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULE_H_
#define SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULE_H_

#include "perfetto/trace_processor/status.h"
#include "src/trace_processor/trace_sorter.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

// Base class for a tokenizer / parser module implementing support for a subset
// of features of the TracePacket proto format. Each ProtoTraceModule subclass
// should be registered in proto_trace_modules.h and can optionally be disabled
// at compile time to remove support for its features from the trace processor.
//
// The trace processor will instantiate a registered (and enabled)
// ProtoTraceModule for each TraceProcessorContext. The tokenizer and parser
// will notify the module about trace data by calling its respective methods.
//
// Registering a module happens at compile time (see proto_trace_modules.h). We
// also avoid virtual methods, so that calling any of the module's methods is
// zero overhead - they can be inlined by the compiler at callsites directly.
class ProtoTraceModule {
 public:
  ProtoTraceModule(TraceProcessorContext* context) : context_(context) {}
  ~ProtoTraceModule() {}

  // The methods below can be overridden by the subclass. They are not virtual
  // for performance: callers will always use pointers to the derived class.
  // Any method that is not overridden will be optimized away by the compiler.

  // Called by ProtoTraceTokenizer for each TracePacket during the tokenization
  // stage, i.e. before sorting. If this returns a non-nullopt status,
  // tokenization of the packet will be aborted after the module.
  base::Optional<util::Status> TokenizePacket(
      const protos::pbzero::TracePacket::Decoder&) {
    return base::nullopt;
  }

  // Called by ProtoTraceParser for each non-ftrace TracePacket after the
  // sorting stage. If this returns a non-nullopt status, parsing of the packet
  // will be aborted after the module.
  base::Optional<util::Status> ParsePacket(
      const protos::pbzero::TracePacket::Decoder&,
      const TraceSorter::TimestampedTracePiece&) {
    return base::nullopt;
  }

  // Called by ProtoTraceParser for each ftrace TracePacket after the sorting
  // stage. Ftrace packets are handled specially here because they are sorted in
  // separate queues per CPU. If this returns a non-nullopt status, parsing of
  // the packet will be aborted after the module.
  base::Optional<util::Status> ParseFtracePacket(
      uint32_t /*cpu*/,
      const TraceSorter::TimestampedTracePiece&) {
    return base::nullopt;
  }

 protected:
  TraceProcessorContext* context() const { return context_; }

 private:
  TraceProcessorContext* context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULE_H_
