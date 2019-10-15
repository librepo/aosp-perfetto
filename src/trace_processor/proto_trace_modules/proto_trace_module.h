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

#include "perfetto/ext/base/optional.h"
#include "perfetto/trace_processor/status.h"
#include "src/trace_processor/trace_sorter.h"

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

// This file contains helper and base class templates for
// ProtoTraceTokenizer/Parser modules. A module implements support for a subset
// of features of the TracePacket proto format. Modules inherit from
// ProtoTraceModuleBase, and should be instantiated using the ProtoTraceModule<>
// wrapper template in proto_trace_modules.h.
//
// To add and integrate a new module:
// (1) Add MyModule as a subclass of ProtoTraceModuleBase<IsEnabled>.
//     Typically, a build-time macro will inform the value of IsEnabled.
//     See ftrace_module.h for an example.
// (2) Add a member of type ProtoTraceModule<MyModule> to ProtoTraceModules
//     (proto_trace_modules.h).
// (3) Add calls to your module's TokenizePacket / ParsePacket methods in
//     ProtoTraceTokenizer and/or ProtoTraceParser (proxying via the wrapper).

// Wrapper class for a module. This wrapper allows modules to be disabled
// disabled at compile time to remove support for its features from the trace
// processor.
//
// The trace processor will instantiate enabled modules for each
// TraceProcessorContext. The tokenizer and parser notify individual modules
// about trace data by calling their respective methods via the wrapper class.
// If the module is enabled, the wrapper will forward the call to the module
// implementation. This way, we avoid virtual methods, so that calling any of
// the module's methods is zero overhead - they can be inlined by the compiler
// at callsites directly.
template <class ModuleType>
class ProtoTraceModule {
 public:
  ProtoTraceModule(TraceProcessorContext* context) {
    if (ModuleType::kEnabled)
      impl_.reset(new ModuleType(context));
  }

  // Called by ProtoTraceTokenizer for each TracePacket during the tokenization
  // stage, i.e. before sorting. If this returns a non-nullopt status,
  // tokenization of the packet will be aborted after the module.
  base::Optional<util::Status> TokenizePacket(
      const protos::pbzero::TracePacket::Decoder& decoder) {
    if (ModuleType::kEnabled)
      return impl_->TokenizePacket(decoder);
    return base::nullopt;
  }

  // Called by ProtoTraceParser for each non-ftrace TracePacket after the
  // sorting stage. If this returns a non-nullopt status, parsing of the packet
  // will be aborted after the module.
  base::Optional<util::Status> ParsePacket(
      const protos::pbzero::TracePacket::Decoder& decoder,
      const TraceSorter::TimestampedTracePiece& ttp) {
    if (ModuleType::kEnabled)
      return impl_->ParsePacket(decoder, ttp);
    return base::nullopt;
  }

  // For FtraceModule only. Called by ProtoTraceParser for each ftrace
  // TracePacket after the sorting stage. Ftrace packets are handled specially
  // here because they are sorted in separate queues per CPU. If this returns a
  // non-nullopt status, parsing of the packet will be aborted after the module.
  base::Optional<util::Status> ParseFtracePacket(
      uint32_t cpu,
      const TraceSorter::TimestampedTracePiece& ttp) {
    if (ModuleType::kEnabled)
      return impl_->ParseFtracePacket(cpu, ttp);
    return base::nullopt;
  }

 private:
  std::unique_ptr<ModuleType> impl_;
};

// Base class for a ProtoTraceModule that can be disabled at compile time.
// Typically, a build-time macro will inform the value of IsEnabled.
template <bool IsEnabled>
class ProtoTraceModuleBase {
 public:
  static constexpr bool kEnabled = IsEnabled;

  ProtoTraceModuleBase(TraceProcessorContext* context) : context_(context) {}
  ~ProtoTraceModuleBase() {}

 protected:
  TraceProcessorContext* context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_PROTO_TRACE_MODULES_PROTO_TRACE_MODULE_H_
