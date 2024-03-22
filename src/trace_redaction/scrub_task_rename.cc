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

#include "src/trace_redaction/scrub_task_rename.h"

#include <string>

#include "perfetto/base/status.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/trace_redaction/proto_util.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"

namespace perfetto::trace_redaction {

namespace {

// Check if the ftrace event bundle contains a rename event. The rename event is
// not tested against the timeline because:
//
//  1. There will be relatively few rename events.
//
//  2. Most rename events will need to redacted, so using check that'll bias to
//    "true", provides little savings (CPU time versus allocations).
bool HasTaskRename(protos::pbzero::FtraceEventBundle::Decoder decoder) {
  for (auto it = decoder.event(); it; ++it) {
    protos::pbzero::FtraceEvent::Decoder event(it->as_bytes());

    if (event.has_task_rename()) {
      return true;
    }
  }

  return false;
}

bool HasTaskRename(protos::pbzero::TracePacket::Decoder decoder) {
  if (!decoder.has_ftrace_events()) {
    return false;
  }

  protos::pbzero::FtraceEventBundle::Decoder value_decoder(
      decoder.ftrace_events());
  return HasTaskRename(std::move(value_decoder));
}

}  // namespace

base::Status ScrubTaskRename::Transform(const Context& context,
                                        std::string* packet) const {
  if (!context.package_uid.has_value()) {
    return base::ErrStatus(
        "Cannot scrub task_rename events, missing package uid.");
  }

  if (context.timeline == nullptr) {
    return base::ErrStatus(
        "Cannot scrub task_rename events, missing timeline.");
  }

  if (!HasTaskRename(protos::pbzero::TracePacket::Decoder(*packet))) {
    return base::OkStatus();
  }

  protozero::HeapBuffered<protos::pbzero::TracePacket> packet_msg;

  protozero::ProtoDecoder packet_decoder(*packet);

  for (auto packet_field = packet_decoder.ReadField(); packet_field.valid();
       packet_field = packet_decoder.ReadField()) {
    if (packet_field.id() !=
        protos::pbzero::TracePacket::kFtraceEventsFieldNumber) {
      proto_util::AppendField(packet_field, packet_msg.get());
      continue;
    }

    if (!HasTaskRename(protos::pbzero::FtraceEventBundle::Decoder(
            packet_field.as_bytes()))) {
      proto_util::AppendField(packet_field, packet_msg.get());
      continue;
    }

    auto* bundle_msg = packet_msg->set_ftrace_events();

    protozero::ProtoDecoder bundle_decoder(packet_field.as_bytes());

    for (auto bundle_field = bundle_decoder.ReadField(); bundle_field.valid();
         bundle_field = bundle_decoder.ReadField()) {
      bool keepField = true;

      if (bundle_field.id() ==
          protos::pbzero::FtraceEventBundle::kEventFieldNumber) {
        // If a pid is not part of it the target packet, then the ftrace event
        // containing the rename event) should be dropped.
        protos::pbzero::FtraceEvent::Decoder ftrace_event(
            bundle_field.as_bytes());

        if (ftrace_event.has_task_rename()) {
          // A pid in the process tree, which is used to populate the timeline,
          // uses signed ints. This means that should be safe to cast the Ftrace
          // event's unsigned pid to the timeline's signed pid.
          auto pid = static_cast<int32_t>(ftrace_event.pid());
          auto slice = context.timeline->Search(ftrace_event.timestamp(), pid);

          keepField = slice.uid == context.package_uid;
        }
      }

      if (keepField) {
        proto_util::AppendField(bundle_field, bundle_msg);
      }
    }
  }

  packet->assign(packet_msg.SerializeAsString());

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
