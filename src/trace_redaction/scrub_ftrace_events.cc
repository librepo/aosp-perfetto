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

#include "src/trace_redaction/scrub_ftrace_events.h"

#include <string>

#include "perfetto/protozero/gen_field_helpers.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

constexpr auto kPacketFieldNumber = protos::pbzero::Trace::kPacketFieldNumber;
constexpr auto kFtraceEventsFieldNumber =
    protos::pbzero::TracePacket::kFtraceEventsFieldNumber;
constexpr auto kEventFieldNumber =
    protos::pbzero::FtraceEventBundle::kEventFieldNumber;

enum class Redact : uint8_t {
  // Some resources in the target need to be redacted.
  kSomething = 0,

  // No resources in the target need to be redacted.
  kNothing = 1,
};

Redact ProbeEvent(const Context& context, const protozero::Field& event) {
  // At this level, there should be very few fields. For example, a
  // sched_switch event only has three values at the event-level:
  //
  //  event {
  //    timestamp: 6702095044306682
  //    pid: 0
  //    sched_switch {
  //      prev_comm: "swapper/2"
  //      prev_pid: 0
  //      prev_prio: 120
  //      prev_state: 0
  //      next_comm: "surfaceflinger"
  //      next_pid: 819
  //      next_prio: 120
  //    }
  //  }

  protozero::ProtoDecoder decoder(event.data(), event.size());

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    if (context.ftrace_packet_allow_list.count(field.id()) != 0) {
      return Redact::kNothing;
    }
  }

  return Redact::kSomething;
}

}  // namespace

base::Status ScrubFtraceEvents::Transform(const Context& context,
                                          std::string* packet) const {
  //  packet {
  //    ftrace_events {
  //      event {
  //        timestamp: 6702095044299807
  //        pid: 0
  //        cpu_idle {              <-- This is the event data (allow-list)
  //          state: 4294967295
  //          cpu_id: 2
  //        }
  //      }
  //    }
  //  }

  protozero::ProtoDecoder d_packet(*packet);

  if (!d_packet.FindField(kFtraceEventsFieldNumber).valid()) {
    return base::OkStatus();
  }

  d_packet.Reset();

  // The most efficient way to re-build the bundle is to use
  // AppendRawProtoBytes(). However, to call AppendRawProtoBytes(), the buffer
  // contain the preamble. The easiest way to get the raw proto for a field is
  // through Field.SerializeAndAppendTo(). The simplist way to go from Field to
  // Message is to serialize to a re-usable buffer.
  std::string intermediate_buffer;

  protozero::internal::gen_helpers::MessageSerializer serializer;

  d_packet.Reset();

  auto* m_packet = serializer.get()->BeginNestedMessage<protozero::Message>(
      kPacketFieldNumber);

  // Copy all non-trace_events fields to the new message.
  intermediate_buffer.clear();
  for (auto f_packet = d_packet.ReadField(); f_packet.valid();
       f_packet = d_packet.ReadField()) {
    if (f_packet.id() != kFtraceEventsFieldNumber) {
      f_packet.SerializeAndAppendTo(&intermediate_buffer);
    }
  }
  m_packet->AppendRawProtoBytes(intermediate_buffer.data(),
                                intermediate_buffer.size());

  // It is safe to assume that there is a kFtraceEventsFieldNumber field
  // because it was tested when entering the function.

  d_packet.Reset();
  auto ftrace_event_bundle = d_packet.FindField(kFtraceEventsFieldNumber);

  protozero::ProtoDecoder d_ftrace_events(ftrace_event_bundle.as_bytes());

  // It is unclear why this works. ftrace_event_field is a field in
  // ftrace_event:
  //
  // packet {            <-- packet_decoder
  //   ftrace_events {   <-- ftrace_event
  //     event {         <-- ftrace_event_field
  //       cpu_idle {}
  //     }
  //   }
  // }
  //
  // When ftrace_event_field is serialized and appended to packet_message,
  // things work. This is unexpected because it's appending an event
  // (ftrace_event_field) to a top-level message (i.e. a packet).
  //
  // It would make more sense to append an event (ftrace_event_field) to a
  // nested-message (a ftrace_events message). However, we this is one, the
  // resulting ftrace_events message can't be parsed.
  //
  // However, when event (ftrace_event_field) is appended to the packet
  // message, the resulting proto is valid.
  intermediate_buffer.clear();
  for (auto f_ftrace_event_bundle = d_ftrace_events.ReadField();
       f_ftrace_event_bundle.valid();
       f_ftrace_event_bundle = d_ftrace_events.ReadField()) {
    if (f_ftrace_event_bundle.id() != kEventFieldNumber ||
        ProbeEvent(context, f_ftrace_event_bundle) == Redact::kNothing) {
      f_ftrace_event_bundle.SerializeAndAppendTo(&intermediate_buffer);
    }
  }
  m_packet->AppendRawProtoBytes(intermediate_buffer.data(),
                                intermediate_buffer.size());

  packet->assign(serializer.SerializeAsString());
  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
