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

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "src/trace_processor/util/status_macros.h"
#include "src/trace_redaction/proto_util.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"

namespace perfetto::trace_redaction {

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

SchedSwitchTransform::~SchedSwitchTransform() = default;

base::Status RedactSchedSwitchHarness::Transform(const Context& context,
                                                 std::string* packet) const {
  protozero::HeapBuffered<protos::pbzero::TracePacket> message;
  protozero::ProtoDecoder decoder(*packet);

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    if (field.id() == protos::pbzero::TracePacket::kFtraceEventsFieldNumber) {
      RETURN_IF_ERROR(
          TransformFtraceEvents(context, field, message->set_ftrace_events()));
    } else {
      proto_util::AppendField(field, message.get());
    }
  }

  packet->assign(message.SerializeAsString());

  return base::OkStatus();
}

base::Status RedactSchedSwitchHarness::TransformFtraceEvents(
    const Context& context,
    protozero::Field ftrace_events,
    protos::pbzero::FtraceEventBundle* message) const {
  PERFETTO_DCHECK(ftrace_events.id() ==
                  protos::pbzero::TracePacket::kFtraceEventsFieldNumber);

  protozero::ProtoDecoder decoder(ftrace_events.as_bytes());

  auto cpu =
      decoder.FindField(protos::pbzero::FtraceEventBundle::kCpuFieldNumber);
  if (!cpu.valid()) {
    return base::ErrStatus(
        "RedactSchedSwitchHarness: missing cpu in ftrace event bundle.");
  }

  Cookie cookie;
  cookie.cpu = cpu.as_int32();

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    if (field.id() == protos::pbzero::FtraceEventBundle::kEventFieldNumber) {
      RETURN_IF_ERROR(
          TransformFtraceEvent(context, cookie, field, message->add_event()));
      continue;
    }

    if (field.id() ==
        protos::pbzero::FtraceEventBundle::kCompactSchedFieldNumber) {
      // TODO(vaage): Replace this with logic specific to the comp sched data
      // type.
      proto_util::AppendField(field, message);
      continue;
    }

    proto_util::AppendField(field, message);
  }

  return base::OkStatus();
}

base::Status RedactSchedSwitchHarness::TransformFtraceEvent(
    const Context& context,
    Cookie& cookie,
    protozero::Field ftrace_event,
    protos::pbzero::FtraceEvent* message) const {
  PERFETTO_DCHECK(ftrace_event.id() ==
                  protos::pbzero::FtraceEventBundle::kEventFieldNumber);

  protozero::ProtoDecoder decoder(ftrace_event.as_bytes());

  auto ts =
      decoder.FindField(protos::pbzero::FtraceEvent::kTimestampFieldNumber);
  if (!ts.valid()) {
    return base::ErrStatus(
        "RedactSchedSwitchHarness: missing timestamp in ftrace event.");
  }

  cookie.ts = ts.as_uint64();

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    if (field.id() == protos::pbzero::FtraceEvent::kSchedSwitchFieldNumber) {
      RETURN_IF_ERROR(TransformFtraceEventSchedSwitch(
          context, cookie, field, message->set_sched_switch()));
    } else {
      proto_util::AppendField(field, message);
    }
  }

  return base::OkStatus();
}

base::Status RedactSchedSwitchHarness::TransformFtraceEventSchedSwitch(
    const Context& context,
    Cookie& cookie,
    protozero::Field sched_switch,
    protos::pbzero::SchedSwitchFtraceEvent* message) const {
  PERFETTO_DCHECK(sched_switch.id() ==
                  protos::pbzero::FtraceEvent::kSchedSwitchFieldNumber);

  protozero::ProtoDecoder decoder(sched_switch.as_bytes());

  auto prev_pid_field = decoder.FindField(
      protos::pbzero::SchedSwitchFtraceEvent::kPrevPidFieldNumber);
  auto prev_comm_field = decoder.FindField(
      protos::pbzero::SchedSwitchFtraceEvent::kPrevCommFieldNumber);

  auto next_pid_field = decoder.FindField(
      protos::pbzero::SchedSwitchFtraceEvent::kNextPidFieldNumber);
  auto next_comm_field = decoder.FindField(
      protos::pbzero::SchedSwitchFtraceEvent::kNextCommFieldNumber);

  if (!prev_pid_field.valid() || !prev_comm_field.valid() ||
      !next_pid_field.valid() || !next_comm_field.valid()) {
    return base::ErrStatus(
        "RedactSchedSwitchHarness: missing prev/next pid and comm data in "
        "switch event.");
  }

  int32_t prev_pid = prev_pid_field.as_int32();
  cookie.prev_comm.assign(prev_comm_field.as_string().data,
                          prev_comm_field.as_string().size);

  int32_t next_pid = next_pid_field.as_int32();
  cookie.next_comm.assign(next_comm_field.as_string().data,
                          next_comm_field.as_string().size);

  for (const auto& transform : transforms_) {
    RETURN_IF_ERROR(transform->Transform(context, cookie.ts, cookie.cpu,
                                         &prev_pid, &cookie.prev_comm));
    RETURN_IF_ERROR(transform->Transform(context, cookie.ts, cookie.cpu,
                                         &next_pid, &cookie.next_comm));
  }

  // Use the new values when possible.
  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    switch (field.id()) {
      case protos::pbzero::SchedSwitchFtraceEvent::kPrevPidFieldNumber:
        message->set_prev_pid(prev_pid);
        break;
      case protos::pbzero::SchedSwitchFtraceEvent::kPrevCommFieldNumber:
        message->set_prev_comm(cookie.prev_comm);
        break;
      case protos::pbzero::SchedSwitchFtraceEvent::kNextPidFieldNumber:
        message->set_next_pid(next_pid);
        break;
      case protos::pbzero::SchedSwitchFtraceEvent::kNextCommFieldNumber:
        message->set_next_comm(cookie.next_comm);
        break;
      default:
        proto_util::AppendField(field, message);
        break;
    }
  }

  return base::OkStatus();
}

// Switch event transformation: Clear the comm value if the thread/process is
// not part of the target packet.
base::Status ClearComms::Transform(const Context& context,
                                   uint64_t ts,
                                   int32_t,
                                   int32_t* pid,
                                   std::string* comm) const {
  PERFETTO_DCHECK(pid);
  PERFETTO_DCHECK(comm);

  if (!context.timeline->PidConnectsToUid(ts, *pid, *context.package_uid)) {
    comm->clear();
  }

  return base::OkStatus();
};

}  // namespace perfetto::trace_redaction
