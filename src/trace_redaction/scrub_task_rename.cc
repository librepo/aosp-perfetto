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

bool SkipRedaction(const Context& context,
                   protos::pbzero::FtraceEvent::Decoder event) {
  // Avoid timeline look-ups whenever possible.
  if (!event.has_task_rename()) {
    return true;
  }

  // A pid in the process tree, which is used to populate the timeline,
  // uses signed ints. This means that should be safe to cast the Ftrace
  // event's unsigned pid to the timeline's signed pid.
  auto pid = static_cast<int32_t>(event.pid());
  auto uid = context.timeline->Search(event.timestamp(), pid).uid;

  return context.package_uid == uid;
}

bool SkipRedaction(const Context& context,
                   protos::pbzero::FtraceEventBundle::Decoder bundle) {
  // Avoid timeline look-ups whenever possible.
  if (!bundle.has_event()) {
    return true;
  }

  // If any event can't be skipped, then the bundle can't be redacted.
  for (auto event = bundle.event(); event; ++event) {
    if (!SkipRedaction(context, protos::pbzero::FtraceEvent::Decoder(*event))) {
      return false;
    }
  }

  return true;
}

bool SkipRedaction(const Context& context,
                   protos::pbzero::TracePacket::Decoder packet) {
  // Avoid timeline look-ups whenever possible.
  return !packet.has_ftrace_events() ||
         SkipRedaction(context, protos::pbzero::FtraceEventBundle::Decoder(
                                    packet.ftrace_events()));
}

}  // namespace

base::Status ScrubTaskRename::Transform(const Context& context,
                                        std::string* packet) const {
  if (!context.package_uid.has_value()) {
    return base::ErrStatus("ScrubTaskRename: missing package uid.");
  }

  if (context.timeline == nullptr) {
    return base::ErrStatus("ScrubTaskRename: missing timeline.");
  }

  if (SkipRedaction(context, protos::pbzero::TracePacket::Decoder(*packet))) {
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

    if (SkipRedaction(context, protos::pbzero::FtraceEventBundle::Decoder(
                                   packet_field.as_bytes()))) {
      proto_util::AppendField(packet_field, packet_msg.get());
      continue;
    }

    auto* bundle_msg = packet_msg->set_ftrace_events();

    protozero::ProtoDecoder bundle_decoder(packet_field.as_bytes());

    for (auto bundle_field = bundle_decoder.ReadField(); bundle_field.valid();
         bundle_field = bundle_decoder.ReadField()) {
      if (bundle_field.id() !=
          protos::pbzero::FtraceEventBundle::kEventFieldNumber) {
        proto_util::AppendField(bundle_field, bundle_msg);
        continue;
      }

      if (SkipRedaction(context, protos::pbzero::FtraceEvent::Decoder(
                                     bundle_field.as_bytes()))) {
        proto_util::AppendField(bundle_field, bundle_msg);
        continue;
      }

      // Drop ftrace event - because it was an rename event for a non-included
      // pid.
    }
  }

  packet->assign(packet_msg.SerializeAsString());

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
