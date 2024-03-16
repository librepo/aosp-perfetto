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

#include "src/trace_redaction/build_timeline.h"

#include "perfetto/ext/base/status_or.h"
#include "src/trace_redaction/timeline.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "protos/perfetto/trace/ftrace/task.pbzero.h"
#include "protos/perfetto/trace/ps/process_tree.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

using TracePacket = protos::pbzero::TracePacket;
using ProcessTree = protos::pbzero::ProcessTree;
using ProcessTree_Process = protos::pbzero::ProcessTree_Process;
using ProcessTree_Thread = protos::pbzero::ProcessTree_Thread;
using FtraceEvent = protos::pbzero::FtraceEvent;
using FtraceEventBundle = protos::pbzero::FtraceEventBundle;
using SchedProcessFreeFtraceEvent = protos::pbzero::SchedProcessFreeFtraceEvent;
using TaskNewtaskFtraceEvent = protos::pbzero::TaskNewtaskFtraceEvent;

// Proces trees appear near the begining of a trace. They don't have any
// explicit information about process/thread start time.
//
// In order to appear in the process tree, the processes and threads had to be
// active before that packet. Since the packet is near the begining, an extreme
// extrapolation could say that the processes and threads in the process tree
// existed since the dawn of time (ts = 0).
//
// Treating the processes and threads as "start at the dawn of time" means data
// from the process tree can be used to modify the process tree.

void MarkOpen(const ProcessTree_Process::Decoder& process, Timeline* timeline) {
  // The uid in the process tree is a int32_t, but in the package list, the uid
  // is a uint64_t.
  auto uid = static_cast<uint64_t>(process.uid());
  auto e = Timeline::Event::Open(0, process.pid(), process.ppid(), uid);
  timeline->Append(e);
}

void MarkOpen(const ProcessTree_Thread::Decoder& thread, Timeline* timeline) {
  auto e = Timeline::Event::Open(0, thread.tid(), thread.tgid());
  timeline->Append(e);
}

void MarkClose(const FtraceEvent::Decoder& event,
               const SchedProcessFreeFtraceEvent::Decoder& process_free,
               Timeline* timeline) {
  auto e = Timeline::Event::Close(event.timestamp(), process_free.pid());
  timeline->Append(e);
}

void MarkOpen(const FtraceEvent::Decoder& event,
              const TaskNewtaskFtraceEvent::Decoder& new_task,
              Timeline* timeline) {
  // Event though pid() is uint32_t. all other pid values use int32_t, so it's
  // assumed to be safe to narrow-cast it.
  auto ppid = static_cast<int32_t>(event.pid());
  auto e = Timeline::Event::Open(event.timestamp(), new_task.pid(), ppid);
  timeline->Append(e);
}

void UpdateTimelineUsingPacket(
    const protos::pbzero::TracePacket::Decoder& packet,
    Timeline* timeline) {
  // There are very few process tress in a trace and they'll only appear in the
  // first N packets where N is small compared to the total number of packets.
  if (packet.has_process_tree()) {
    ProcessTree::Decoder list_decoder(packet.process_tree());

    for (auto it = list_decoder.processes(); it; ++it) {
      ProcessTree_Process::Decoder process(*it);
      MarkOpen(process, timeline);
    }

    for (auto it = list_decoder.threads(); it; ++it) {
      ProcessTree_Thread::Decoder thread(*it);
      MarkOpen(thread, timeline);
    }
  }

  if (packet.has_ftrace_events()) {
    FtraceEventBundle::Decoder ftrace_events(packet.ftrace_events());

    for (auto it = ftrace_events.event(); it; ++it) {
      // The event has its own timestamp. It is used instead of the packet
      // timestamp because it is more accurate.
      FtraceEvent::Decoder event(*it);

      if (event.has_task_newtask()) {
        TaskNewtaskFtraceEvent::Decoder new_task(event.task_newtask());
        MarkOpen(event, new_task, timeline);
      }

      if (event.has_sched_process_free()) {
        SchedProcessFreeFtraceEvent::Decoder sched_process_free(
            event.sched_process_free());
        MarkClose(event, sched_process_free, timeline);
      }
    }
  }
}

}  // namespace

base::StatusOr<CollectPrimitive::ContinueCollection> BuildTimeline::Collect(
    const TracePacket::Decoder& packet,
    Context* context) const {
  // This should only be true on the first `BuildTimeline::Collect()` call.
  if (context->timeline == nullptr) {
    context->timeline.reset(new Timeline());
  }

  UpdateTimelineUsingPacket(packet, context->timeline.get());
  return ContinueCollection::kNextPacket;
}

}  // namespace perfetto::trace_redaction
