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

#include "primitive.h"

#include "../../framework/context.h"
#include "../../framework/primitive.h"
#include "inflate_working_state.h"
#include "perfetto/base/status.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {

base::Status InflateCompactSchedInternTable(Context* context,
                                            protos::gen::Trace* trace) {
  // Share a working state across the whole primitive to avoid memory
  // re-allocations.
  InflateWorkingState working_state;

  for (auto& packet : *trace->mutable_packet()) {
    if (packet.has_ftrace_events()) {
      if (packet.ftrace_events().has_compact_sched()) {
        auto& sched = *packet.mutable_ftrace_events()->mutable_compact_sched();

        working_state.Begin(sched.intern_table());
        working_state.Remap(sched.mutable_waking_comm_index());
        working_state.Remap(sched.mutable_switch_next_comm_index());
        working_state.End(sched.mutable_intern_table());
      }
    }
  }

  context->volatile_components.compressed_intern_tables = false;

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
