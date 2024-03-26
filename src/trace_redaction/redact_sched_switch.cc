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

#include "src/trace_redaction/redact_sched_switch.h"

#include <string>

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/trace_redaction/proto_util.h"

namespace perfetto::trace_redaction {

namespace {

// Redact sched switch trace events in an ftrace event bundle:
//
//  event {
//    timestamp: 6702093744772646
//    pid: 0
//    sched_switch {
//      prev_comm: "swapper/0"
//      prev_pid: 0
//      prev_prio: 120
//      prev_state: 0
//      next_comm: "writer"
//      next_pid: 23020
//      next_prio: 96
//    }
//  }
//
// In the above message, it should be noted that "event.pid" will always be
// equal to "event.sched_switch.prev_pid".
//
// "ftrace_event_bundle_message" is the ftrace event bundle (contains a
// collection of ftrace event messages) because data in a sched_switch message
// is needed in order to know if the event should be added to the bundle.
void RedactEvent(
    const Context& context,
    protozero::Field bundle_field,
    protos::pbzero::FtraceEventBundle* ftrace_event_bundle_message) {
  PERFETTO_DCHECK(context.timeline);
  PERFETTO_DCHECK(context.package_uid.has_value());

  PERFETTO_DCHECK(bundle_field.valid());
  PERFETTO_DCHECK(bundle_field.id() ==
                  protos::pbzero::FtraceEventBundle::kEventFieldNumber);

  PERFETTO_DCHECK(ftrace_event_bundle_message);

  protozero::ProtoDecoder event_decoder(bundle_field.as_bytes());

  protozero::Field switch_field_probe = event_decoder.FindField(
      protos::pbzero::FtraceEvent::kSchedSwitchFieldNumber);

  // If there is no sched switch message (e.g. cpu idle message), then append
  // the message without redaction. If this message should be redacted, it will
  // be redacted at a later time.
  if (!switch_field_probe.valid()) {
    proto_util::AppendField(bundle_field, ftrace_event_bundle_message);
    return;
  }

  // If there is no timestamp in the event, it is not possible to query the
  // timeline. This is too risky to keep.
  protozero::Field timestamp = event_decoder.FindField(
      protos::pbzero::FtraceEvent::kTimestampFieldNumber);
  if (!timestamp.valid()) {
    return;
  }

  protozero::ProtoDecoder sched_decoder(switch_field_probe.as_bytes());

  protozero::Field prev_pid = sched_decoder.FindField(
      protos::pbzero::SchedSwitchFtraceEvent::kPrevPidFieldNumber);
  protozero::Field next_pid = sched_decoder.FindField(
      protos::pbzero::SchedSwitchFtraceEvent::kNextPidFieldNumber);

  // There must be a prev pid and a next pid. Otherwise, the event is invalid.
  // Dropping the event is the safest option.
  if (!prev_pid.valid() || !next_pid.valid()) {
    return;
  }

  auto uid = context.package_uid.value();

  auto prev_slice =
      context.timeline->Search(timestamp.as_uint64(), prev_pid.as_int32());
  auto next_slice =
      context.timeline->Search(timestamp.as_uint64(), next_pid.as_int32());

  // Build a new event, replacing clearing the comm values when needed. The pid
  // values are not changed. Another primitive will need to replace the pids
  // because additional context is needed - and will be common across multiple
  // primitives.
  auto* event_message = ftrace_event_bundle_message->add_event();

  for (auto event_field = event_decoder.ReadField(); event_field.valid();
       event_field = event_decoder.ReadField()) {
    if (event_field.id() !=
        protos::pbzero::FtraceEvent::kSchedSwitchFieldNumber) {
      proto_util::AppendField(event_field, event_message);
      continue;
    }

    auto switch_sched_message = event_message->set_sched_switch();

    // There must always be a comm value. If an event doesn't have valid comm
    // values, the slices in the UI will appear as "never ending." Using an
    // empty string solves this problem.
    for (auto switch_field = sched_decoder.ReadField(); switch_field.valid();
         switch_field = sched_decoder.ReadField()) {
      switch (switch_field.id()) {
        case protos::pbzero::SchedSwitchFtraceEvent::kPrevCommFieldNumber:
          if (prev_slice.uid == uid) {
            proto_util::AppendField(switch_field, switch_sched_message);
          } else {
            switch_sched_message->set_prev_comm("");
          }
          break;

        case protos::pbzero::SchedSwitchFtraceEvent::kNextCommFieldNumber: {
          if (next_slice.uid == uid) {
            proto_util::AppendField(switch_field, switch_sched_message);
          } else {
            switch_sched_message->set_next_comm("");
          }
          break;
        }

        default:
          proto_util::AppendField(switch_field, switch_sched_message);
          break;
      }
    }
  }
}

}  // namespace

base::Status RedactSchedSwitch::Transform(const Context& context,
                                          std::string* packet) const {
  if (packet == nullptr || packet->empty()) {
    return base::ErrStatus("RedactSchedSwitch: null or empty packet.");
  }

  if (!context.package_uid.has_value()) {
    return base::ErrStatus("RedactSchedSwitch: missing packet uid.");
  }

  if (!context.timeline) {
    return base::ErrStatus("RedactSchedSwitch: missing timeline.");
  }

  protozero::ProtoDecoder packet_decoder(*packet);

  auto trace_event_bundle = packet_decoder.FindField(
      protos::pbzero::TracePacket::kFtraceEventsFieldNumber);

  if (!trace_event_bundle.valid()) {
    return base::OkStatus();
  }

  protozero::HeapBuffered<protos::pbzero::TracePacket> packet_message;

  for (auto packet_field = packet_decoder.ReadField(); packet_field.valid();
       packet_field = packet_decoder.ReadField()) {
    if (packet_field.id() !=
        protos::pbzero::TracePacket::kFtraceEventsFieldNumber) {
      proto_util::AppendField(packet_field, packet_message.get());
      continue;
    }

    protozero::ProtoDecoder bundle_decoder(packet_field.as_bytes());

    auto* bundle_message = packet_message->set_ftrace_events();

    for (auto field = bundle_decoder.ReadField(); field.valid();
         field = bundle_decoder.ReadField()) {
      if (field.id() == protos::pbzero::FtraceEventBundle::kEventFieldNumber) {
        RedactEvent(context, field, bundle_message);
      } else {
        proto_util::AppendField(field, bundle_message);
      }
    }
  }

  *packet = packet_message.SerializeAsString();

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
