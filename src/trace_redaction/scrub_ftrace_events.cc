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

#include "perfetto/protozero/message.h"
#include "perfetto/protozero/message_arena.h"
#include "perfetto/protozero/scattered_heap_buffer.h"

#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

constexpr auto kFtraceEventsFieldNumber =
    protos::pbzero::TracePacket::kFtraceEventsFieldNumber;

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

  protozero::ScatteredHeapBuffer allocation_delegate;
  protozero::ScatteredStreamWriter writer(&allocation_delegate);
  protozero::MessageArena arena;

  allocation_delegate.set_writer(&writer);

  // In order to pass field data to the writer, it needs to go through a string.
  // This acts as a bridge between fields and messages.
  std::string intermediate_buffer;
  intermediate_buffer.reserve(512);

  protos::pbzero::TracePacket m_trace_packet;
  m_trace_packet.Reset(&writer, &arena);

  // Copy all packet-level fields (mod the ftrace bundle).
  for (auto f_packet = d_packet.ReadField(); f_packet.valid();
       f_packet = d_packet.ReadField()) {
    if (f_packet.id() != kFtraceEventsFieldNumber) {
      f_packet.SerializeAndAppendTo(&intermediate_buffer);
    }
  }

  m_trace_packet.AppendRawProtoBytes(intermediate_buffer.data(),
                                     intermediate_buffer.size());
  intermediate_buffer.clear();

  protozero::ProtoDecoder d_ftrace_events(
      d_packet.FindField(kFtraceEventsFieldNumber).as_bytes());

  // Copy all ftrace bundle non-event fields and all allowlisted event fields.
  for (auto f_ftrace_event_bundle = d_ftrace_events.ReadField();
       f_ftrace_event_bundle.valid();
       f_ftrace_event_bundle = d_ftrace_events.ReadField()) {
    bool drop =
        f_ftrace_event_bundle.id() ==
            protos::pbzero::FtraceEventBundle::kEventFieldNumber &&
        ProbeEvent(context, f_ftrace_event_bundle) == Redact::kSomething;

    if (!drop) {
      f_ftrace_event_bundle.SerializeAndAppendTo(&intermediate_buffer);
    }
  }

  m_trace_packet.set_ftrace_events()->AppendRawProtoBytes(
      intermediate_buffer.data(), intermediate_buffer.size());
  m_trace_packet.Finalize();

  // Make sure the output buffer has enough space. Doing this now avoids
  // multiple allocations.
  packet->clear();
  packet->reserve(writer.written());

  for (const auto& slice : allocation_delegate.GetSlices()) {
    auto range = slice.GetUsedRange();
    packet->append(reinterpret_cast<char*>(range.begin), range.size());
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
