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

#include "src/trace_redaction/annotate_cpu_occupancy.h"

#include "perfetto/base/status.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_redaction {

base::Status AnnotateCpuOccupancy::Begin(Context* context) const {
  // There can be more than one data source for timeline information.
  if (!context->timeline) {
    context->timeline = std::make_unique<ProcessThreadTimeline>();
  }

  return base::OkStatus();
}

base::Status AnnotateCpuOccupancy::Collect(
    const protos::pbzero::TracePacket::Decoder& decoder,
    Context* context) const {
  if (!decoder.has_ftrace_events()) {
    return base::OkStatus();
  }

  protozero::ProtoDecoder ftrace_events(decoder.ftrace_events());

  for (auto ftrace_events_it = ftrace_events.ReadField();
       ftrace_events_it.valid(); ftrace_events_it = ftrace_events.ReadField()) {
    if (ftrace_events_it.id() ==
        protos::pbzero::FtraceEventBundle::kEventFieldNumber) {
      RETURN_IF_ERROR(
          ConsumeFtraceEvent(ftrace_events_it, context->timeline.get()));
    }

    if (ftrace_events_it.id() ==
        protos::pbzero::FtraceEventBundle::kCompactSchedFieldNumber) {
      RETURN_IF_ERROR(
          ConsumeCompSched(ftrace_events_it, context->timeline.get()));
    }
  }

  return base::OkStatus();
}

base::Status AnnotateCpuOccupancy::End(Context* context) const {
  context->timeline->Sort();
  return base::OkStatus();
}

base::Status AnnotateCpuOccupancy::ConsumeFtraceEvent(
    protozero::Field field,
    ProcessThreadTimeline* timeline) const {
  if (field.id() != protos::pbzero::FtraceEventBundle::kEventFieldNumber) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: Expecting ftrace_event field, but got something "
        "else.");
  }

  protozero::ProtoDecoder ftrace_event(field.as_bytes());

  auto ts_field = ftrace_event.FindField(
      protos::pbzero::FtraceEvent::kTimestampFieldNumber);

  if (!ts_field.valid()) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: Found ftrace event without a timestamp.");
  }

  auto sched_waking_field = ftrace_event.FindField(
      protos::pbzero::FtraceEvent::kSchedWakingFieldNumber);

  if (!sched_waking_field.valid()) {
    return base::OkStatus();
  }

  protozero::ProtoDecoder sched_waking(sched_waking_field.as_bytes());

  auto pid = sched_waking.FindField(
      protos::pbzero::SchedWakingFtraceEvent::kPidFieldNumber);

  if (!pid.valid()) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: Missing pid from sched_waking.");
  }

  auto cpu = sched_waking.FindField(
      protos::pbzero::SchedWakingFtraceEvent::kTargetCpuFieldNumber);

  if (!cpu.valid()) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: Missing cpu from sched_waking.");
  }

  timeline->Annotate({ts_field.as_uint64(), pid.as_int32(), cpu.as_int32()});

  return base::OkStatus();
}

base::Status AnnotateCpuOccupancy::ConsumeCompSched(
    protozero::Field field,
    ProcessThreadTimeline* timeline) const {
  constexpr auto kVarInt = protozero::proto_utils::ProtoWireType::kVarInt;

  if (field.id() !=
      protos::pbzero::FtraceEventBundle::kCompactSchedFieldNumber) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: Expecting compact_sched field, but got "
        "something else.");
  }

  bool error;
  protos::pbzero::FtraceEventBundle::CompactSched::Decoder d(field.as_bytes());

  auto ts_field = d.FindField(protos::pbzero::FtraceEventBundle::CompactSched::
                                  kWakingTimestampFieldNumber);
  protozero::PackedRepeatedFieldIterator<kVarInt, uint64_t> ts_it(
      ts_field.data(), ts_field.size(), &error);

  if (error) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: invalid waking timestamps field.");
  }

  auto pid_field = d.FindField(
      protos::pbzero::FtraceEventBundle::CompactSched::kWakingPidFieldNumber);
  protozero::PackedRepeatedFieldIterator<kVarInt, int32_t> pid_it(
      pid_field.data(), pid_field.size(), &error);

  if (error) {
    return base::ErrStatus("AnnotateCpuOccupancy: invalid waking pids field.");
  }

  auto cpu_field = d.FindField(protos::pbzero::FtraceEventBundle::CompactSched::
                                   kWakingTargetCpuFieldNumber);
  protozero::PackedRepeatedFieldIterator<kVarInt, int32_t> cpu_it(
      cpu_field.data(), cpu_field.size(), &error);

  if (error) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: invalid waking target cpu field.");
  }

  while (ts_it && pid_it && cpu_it) {
    auto ts = *ts_it;
    auto pid = *pid_it;
    auto cpu = *cpu_it;

    timeline->Annotate({ts, pid, cpu});

    ++ts_it;
    ++pid_it;
    ++cpu_it;
  }

  if (ts_it || pid_it || cpu_it) {
    return base::ErrStatus(
        "AnnotateCpuOccupancy: all iterators should be exhausted but some are "
        "not.");
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
