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

#include "src/trace_redaction/filter_sched_waking_events.h"

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "src/trace_processor/util/status_macros.h"
#include "src/trace_redaction/proto_util.h"

namespace perfetto::trace_redaction {

namespace {
bool IsTrue(bool value) {
  return value;
}
}  // namespace

FilterSchedWakingEvents::Filter::~Filter() = default;

base::Status FilterSchedWakingEvents::Transform(const Context& context,
                                                std::string* packet) const {
  if (!context.package_uid.has_value()) {
    return base::ErrStatus("FilterSchedWakingEvents: missing packet uid.");
  }

  if (!context.timeline) {
    return base::ErrStatus("FilterSchedWakingEvents: missing timeline.");
  }

  if (!packet || packet->empty()) {
    return base::ErrStatus("FilterSchedWakingEvents: missing packet.");
  }

  protozero::HeapBuffered<protos::pbzero::TracePacket> packet_message;

  protozero::ProtoDecoder packet_decoder(*packet);

  for (auto field = packet_decoder.ReadField(); field.valid();
       field = packet_decoder.ReadField()) {
    if (field.id() == protos::pbzero::TracePacket::kFtraceEventsFieldNumber) {
      RETURN_IF_ERROR(TransformFtraceEvents(
          context, field.as_bytes(), packet_message->set_ftrace_events()));
    } else {
      proto_util::AppendField(field, packet_message.get());
    }
  }

  packet->assign(packet_message.SerializeAsString());

  return base::OkStatus();
}

base::Status FilterSchedWakingEvents::TransformFtraceEvents(
    const Context& context,
    protozero::ConstBytes events,
    protos::pbzero::FtraceEventBundle* events_message) const {
  protozero::ProtoDecoder decoder(events);

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    switch (field.id()) {
      case protos::pbzero::FtraceEventBundle::kEventFieldNumber: {
        auto keep_ftrace_event = KeepFtraceEvent(context, field.as_bytes());
        RETURN_IF_ERROR(keep_ftrace_event.status());

        if (*keep_ftrace_event) {
          proto_util::AppendField(field, events_message);
        }

        break;
      }

      case protos::pbzero::FtraceEventBundle::kCompactSchedFieldNumber: {
        RETURN_IF_ERROR(TransformCompactSched(
            context, field.as_bytes(), events_message->set_compact_sched()));
        break;
      }

      default: {
        proto_util::AppendField(field, events_message);
        break;
      }
    }
  }

  return base::OkStatus();
}

// TODO(vaage): Verify that fields exists before using them.
base::StatusOr<bool> FilterSchedWakingEvents::KeepFtraceEvent(
    const Context& context,
    protozero::ConstBytes event) const {
  protozero::ProtoDecoder decoder(event);

  auto ts =
      decoder.FindField(protos::pbzero::FtraceEvent::kTimestampFieldNumber);
  auto waking =
      decoder.FindField(protos::pbzero::FtraceEvent::kSchedWakingFieldNumber);

  if (waking.valid()) {
    protozero::ProtoDecoder waking_event(waking.as_bytes());
    auto wakee = waking_event.FindField(
        protos::pbzero::SchedWakingFtraceEvent::kPidFieldNumber);

    return filter_->Includes(context, ts.as_uint64(), wakee.as_int32());
  }

  return true;
}

base::Status FilterSchedWakingEvents::TransformCompactSched(
    const Context& context,
    protozero::ConstBytes compact_sched,
    protos::pbzero::FtraceEventBundle::CompactSched* compact_sched_message)
    const {
  protos::pbzero::FtraceEventBundle::CompactSched::Decoder decoder(
      compact_sched);

  std::array<bool, 6> parse_errors = {false, false, false, false, false, false};

  // Because both arrays (switch and waking) are ordered by time but move along
  // the x axis (time) at different variable rates, a two cursor approach can be
  // used to create a linear look up (similar to the merge in merge sort).
  //
  // A note on readability, because the waking iterators are the primary focus,
  // they won't have a "waking" prefix.
  auto it_comm_index = decoder.waking_comm_index(&parse_errors.at(0));
  auto it_common_flags = decoder.waking_common_flags(&parse_errors.at(1));
  auto it_pid = decoder.waking_pid(&parse_errors.at(2));
  auto it_prio = decoder.waking_prio(&parse_errors.at(3));
  auto it_target_cpu = decoder.waking_target_cpu(&parse_errors.at(4));
  auto it_timestamp = decoder.waking_timestamp(&parse_errors.at(5));

  if (std::any_of(parse_errors.begin(), parse_errors.end(), IsTrue)) {
    return base::ErrStatus(
        "FilterSchedWakingEvents: failed to parse CompactSched.");
  }

  protozero::PackedVarInt var_comm_index;
  protozero::PackedVarInt var_common_flags;
  protozero::PackedVarInt var_pid;
  protozero::PackedVarInt var_prio;
  protozero::PackedVarInt var_target_cpu;
  protozero::PackedVarInt var_timestamp;

  uint64_t ts_error = 0;
  uint64_t ts = 0;

  while (it_comm_index && it_common_flags && it_pid && it_prio &&
         it_target_cpu && it_timestamp) {
    ts_error += *it_timestamp;
    ts += *it_timestamp;

    if (filter_->Includes(context, ts, *it_pid)) {
      var_comm_index.Append(*it_comm_index);
      var_common_flags.Append(*it_common_flags);
      var_pid.Append(*it_pid);
      var_prio.Append(*it_prio);
      var_target_cpu.Append(*it_target_cpu);
      var_timestamp.Append(ts_error);

      ts_error = 0;
    }

    ++it_comm_index;
    ++it_common_flags;
    ++it_pid;
    ++it_prio;
    ++it_target_cpu;
    ++it_timestamp;
  }

  if (it_comm_index || it_common_flags || it_pid || it_prio || it_target_cpu ||
      it_timestamp) {
    return base::ErrStatus(
        "FilterSchedWakingEvents: uneven associative arrays.");
  }

  // Copy everything into the compact message, replacing the waking data. The
  // for-each-field pattern is being use since there are 5 switch fields that
  // use var int encoded data, which doesn't work with "get from decoder and
  // set in message".
  decoder.Reset();

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    switch (field.id()) {
      case protos::pbzero::FtraceEventBundle::CompactSched::
          kWakingCommIndexFieldNumber:
        compact_sched_message->set_waking_comm_index(var_comm_index);
        break;

      case protos::pbzero::FtraceEventBundle::CompactSched::
          kWakingCommonFlagsFieldNumber:
        compact_sched_message->set_waking_common_flags(var_common_flags);
        break;

      case protos::pbzero::FtraceEventBundle::CompactSched::
          kWakingPidFieldNumber:
        compact_sched_message->set_waking_pid(var_pid);
        break;

      case protos::pbzero::FtraceEventBundle::CompactSched::
          kWakingPrioFieldNumber:
        compact_sched_message->set_waking_prio(var_prio);
        break;

      case protos::pbzero::FtraceEventBundle::CompactSched::
          kWakingTargetCpuFieldNumber:
        compact_sched_message->set_waking_target_cpu(var_target_cpu);
        break;

      case protos::pbzero::FtraceEventBundle::CompactSched::
          kWakingTimestampFieldNumber:
        compact_sched_message->set_waking_timestamp(var_timestamp);
        break;

      default:
        proto_util::AppendField(field, compact_sched_message);
        break;
    }
  }

  return base::OkStatus();
}

bool KeepWakingTarget::Includes(const Context& context,
                                uint64_t ts,
                                int32_t wakee) const {
  PERFETTO_DCHECK(context.timeline);
  PERFETTO_DCHECK(context.package_uid.has_value());

  return context.timeline->PidConnectsToUid(ts, wakee, *context.package_uid);
}

}  // namespace perfetto::trace_redaction
