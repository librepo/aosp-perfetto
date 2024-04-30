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

#include "src/trace_redaction/collect_system_info.h"

#include "perfetto/protozero/field.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "protos/perfetto/trace/ps/process_tree.pbzero.h"

namespace perfetto::trace_redaction {

namespace {
template <uint32_t field_id>
void IncludeCpu(protozero::ConstBytes object, SystemInfo* info) {
  protozero::ProtoDecoder decoder(object);

  auto field = decoder.FindField(field_id);

  if (field.valid()) {
    info->ReserveCpu(field.as_uint32());
  }
}

template <uint32_t field_id>
void IncludePid(protozero::Field object, SystemInfo* info) {
  protozero::ProtoDecoder decoder(object.as_bytes());
  auto field = decoder.FindField(field_id);

  if (field.valid()) {
    info->ReserveTid(field.as_int32());
  }
}

}  // namespace

base::Status CollectSystemInfo::Begin(Context* context) const {
  // Other primitives are allows to push more data into the system info (e.g.
  // another source of pids).
  if (!context->system_info.has_value()) {
    context->system_info.emplace();
  }

  return base::OkStatus();
}

base::Status CollectSystemInfo::Collect(
    const protos::pbzero::TracePacket::Decoder& packet,
    Context* context) const {
  auto* system_info = &context->system_info.value();

  if (packet.has_process_tree()) {
    ExploreProcessTree(packet.process_tree(), system_info);
  }

  if (packet.has_ftrace_events()) {
    ExploreFtraceEvents(packet.ftrace_events(), system_info);
  }

  return base::OkStatus();
}

void CollectSystemInfo::ExploreProcessTree(protozero::ConstBytes bytes,
                                           SystemInfo* info) const {
  protozero::ProtoDecoder tree(bytes);

  for (auto field = tree.ReadField(); field.valid(); field = tree.ReadField()) {
    switch (field.id()) {
      case protos::pbzero::ProcessTree::kThreadsFieldNumber: {
        IncludePid<protos::pbzero::ProcessTree::Thread::kTgidFieldNumber>(field,
                                                                          info);
        IncludePid<protos::pbzero::ProcessTree::Thread::kTidFieldNumber>(field,
                                                                         info);
        break;
      }

      case protos::pbzero::ProcessTree::kProcessesFieldNumber: {
        IncludePid<protos::pbzero::ProcessTree::Process::kPpidFieldNumber>(
            field, info);
        IncludePid<protos::pbzero::ProcessTree::Process::kPidFieldNumber>(field,
                                                                          info);
        break;
      }

      default:
        break;
    }
  }
}

//  packet {
//    ftrace_events {
//      cpu: 7
//      event {
//        timestamp: 6702093743527386
//        pid: 0
//        sched_waking { ... }
//      }
//      ...
//    }
//  }
void CollectSystemInfo::ExploreFtraceEvents(protozero::ConstBytes ftrace_events,
                                            SystemInfo* info) const {
  IncludeCpu<protos::pbzero::FtraceEventBundle::kCpuFieldNumber>(ftrace_events,
                                                                 info);

  protozero::ProtoDecoder decoder(ftrace_events);

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    if (field.id() == protos::pbzero::FtraceEventBundle::kEventFieldNumber) {
      ExploreFtraceEvent(field, info);
    }
  }
}

//  event {
//    timestamp: 6702093743527386
//    pid: 0
//    sched_waking { ... }
//  }
//
//  event {
//    timestamp: 6702093743527386
//    pid: 0
//    sched_switch { ... }
//  }
void CollectSystemInfo::ExploreFtraceEvent(protozero::Field ftrace_event,
                                           SystemInfo* info) const {
  // This is not necessary as switch and waking events will contain these value,
  // however, we include it to have better coverage.
  IncludePid<protos::pbzero::FtraceEvent::kPidFieldNumber>(ftrace_event, info);

  protozero::ProtoDecoder decoder(ftrace_event.as_bytes());

  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    switch (field.id()) {
      //  sched_switch {
      //    prev_comm: "FMOD stream thr"
      //    prev_pid: 7174
      //    prev_prio: 104
      //    prev_state: 1
      //    next_comm: "swapper/7"
      //    next_pid: 0
      //    next_prio: 120
      //  }
      case protos::pbzero::FtraceEvent::kSchedSwitchFieldNumber:
        IncludePid<protos::pbzero::SchedSwitchFtraceEvent::kPrevPidFieldNumber>(
            field, info);
        IncludePid<protos::pbzero::SchedSwitchFtraceEvent::kNextPidFieldNumber>(
            field, info);
        break;

      //  sched_waking {
      //    comm: "FMOD stream thr"
      //    pid: 7174
      //    prio: 104
      //    success: 1
      //    target_cpu: 7
      //  }
      case protos::pbzero::FtraceEvent::kSchedWakingFieldNumber:
        IncludePid<protos::pbzero::SchedWakingFtraceEvent::kPidFieldNumber>(
            field, info);
        IncludeCpu<
            protos::pbzero::SchedWakingFtraceEvent::kTargetCpuFieldNumber>(
            field.as_bytes(), info);
        break;

      default:
        break;
    }
  }
}

base::Status BuildSyntheticThreads::Build(Context* context) const {
  if (!context->system_info.has_value()) {
    return base::ErrStatus("BuildThreadMap: missing system info.");
  }

  if (context->synthetic_threads.has_value()) {
    return base::ErrStatus(
        "BuildThreadMap: synthetic threads were already initialized.");
  }

  auto& system_info = context->system_info.value();
  auto& synthetic_threads = context->synthetic_threads.emplace();

  auto cpu_count = system_info.cpu_count();

  synthetic_threads.tgid = system_info.ReserveTid();
  synthetic_threads.tids.resize(cpu_count);

  for (uint32_t cpu = 0; cpu < cpu_count; ++cpu) {
    synthetic_threads.tids[cpu] = system_info.ReserveTid();
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
