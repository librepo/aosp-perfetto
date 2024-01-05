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

#include <algorithm>
#include <tuple>

#include "perfetto/base/status.h"
#include "protos/perfetto/trace/android/packages_list.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"
#include "src/trace_redaction/framework/context.h"
#include "src/trace_redaction/framework/primitive.h"

namespace perfetto::trace_redaction {
namespace {

bool ShouldRemovePacket(const protos::gen::TracePacket& packet) {
  const auto keep = {packet.has_process_tree(),
                     packet.has_process_stats(),
                     packet.has_clock_snapshot(),
                     packet.has_sys_stats(),
                     packet.has_trace_config(),
                     packet.has_trace_stats(),
                     packet.has_system_info(),
                     packet.has_trigger(),
                     packet.has_cpu_info(),
                     packet.has_service_event(),
                     packet.has_initial_display_state(),
                     packet.has_frame_timeline_event(),
                     packet.has_android_system_property(),
                     packet.has_synchronization_marker(),
                     packet.has_ftrace_events()};

  return std::find(keep.begin(), keep.end(), true) == keep.end();
}

}  // namespace

base::Status DropTracePackets(Context* context, protos::gen::Trace* trace) {
  std::ignore = context;

  std::ignore =
      std::remove_if(trace->mutable_packet()->begin(),
                     trace->mutable_packet()->end(), ShouldRemovePacket);

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
