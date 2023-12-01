/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_TYPES_MACHINE_TRACKER_H_
#define SRC_TRACE_PROCESSOR_TYPES_MACHINE_TRACKER_H_

#include <functional>
#include <vector>

#include "perfetto/trace_processor/basic_types.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;
class ProtoTraceReader;

// Supports multi-machine tracing in the trace processor.
class MachineTracker {
 public:
  MachineTracker(ProtoTraceReader* primary_reader,
                 TraceProcessorContext* primary_context);
  TraceProcessorContext* GetOrCreateContext(MachineId);
  ProtoTraceReader* GetOrCreateReader(MachineId);

  using RegisterModulesFn = void (*)(TraceProcessorContext*);
  static void SetRegisterAdditionalModulesFn(RegisterModulesFn init_context_fn);

 private:
  ProtoTraceReader* primary_reader_;
  // The default TraceProcessorContext instance.
  TraceProcessorContext* primary_context_;
  // Stores non-default contexts. Is only populated in the primary context.
  std::vector<std::pair<MachineId, TraceProcessorContext>> contexts_by_machine_;

  // Support multi-machine tracing.
  // Stores non-default reader instances.
  std::vector<std::pair<MachineId, std::unique_ptr<ProtoTraceReader>>>
      readers_by_machine_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_TYPES_MACHINE_TRACKER_H_
