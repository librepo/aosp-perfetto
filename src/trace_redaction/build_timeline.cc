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

#include "src/trace_redaction/process_thread_timeline.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "protos/perfetto/trace/ftrace/task.pbzero.h"
#include "protos/perfetto/trace/ps/process_tree.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {

base::Status BuildTimeline::Begin(Context* context) const {
  if (context->timeline) {
    return base::ErrStatus("BuildTimeline: timeline already initialized.");
  }

  context->timeline = std::make_unique<ProcessThreadTimeline>();

  return base::OkStatus();
}

base::Status BuildTimeline::Collect(
    const protos::pbzero::TracePacket::Decoder& packet,
    Context* context) const {
  // Unlike ftrace events, process trees do not provide per-process or
  // per-thread timing information. The packet has timestamp and the process
  // tree has collection_end_timestamp (collection_end_timestamp > timestamp).
  //
  // The packet's timestamp based on the assumption that in order to be
  // collected, the processes and threads had to exist before "now".
  if (packet.has_process_tree()) {
    AppendEvents(packet.timestamp(),
                 protos::pbzero::ProcessTree::Decoder(packet.process_tree()),
                 context->timeline.get());
  }

  if (packet.has_ftrace_events()) {
    AppendEvents(
        protos::pbzero::FtraceEventBundle::Decoder(packet.ftrace_events()),
        context->timeline.get());
  }

  return base::OkStatus();
}

base::Status BuildTimeline::End(Context* context) const {
  PERFETTO_DCHECK(context->timeline);
  context->timeline->Sort();
  return base::OkStatus();
}

void BuildTimeline::MarkOpen(
    uint64_t ts,
    const protos::pbzero::ProcessTree::Process::Decoder& process,
    ProcessThreadTimeline* timeline) const {
  // The uid in the process tree is a int32_t, but in the package list, the uid
  // is a uint64_t.
  auto uid = static_cast<uint64_t>(process.uid());
  auto e = ProcessThreadTimeline::Event::Open(ts, process.pid(), process.ppid(),
                                              uid);
  timeline->Append(e);
}

void BuildTimeline::MarkOpen(
    uint64_t ts,
    const protos::pbzero::ProcessTree::Thread::Decoder& thread,
    ProcessThreadTimeline* timeline) const {
  auto e = ProcessThreadTimeline::Event::Open(ts, thread.tid(), thread.tgid());
  timeline->Append(e);
}

void BuildTimeline::MarkClose(
    const protos::pbzero::FtraceEvent::Decoder& event,
    const protos::pbzero::SchedProcessFreeFtraceEvent::Decoder& process_free,
    ProcessThreadTimeline* timeline) const {
  auto e = ProcessThreadTimeline::Event::Close(event.timestamp(),
                                               process_free.pid());
  timeline->Append(e);
}

void BuildTimeline::MarkOpen(
    const protos::pbzero::FtraceEvent::Decoder& event,
    const protos::pbzero::TaskNewtaskFtraceEvent::Decoder& new_task,
    ProcessThreadTimeline* timeline) const {
  // Event though pid() is uint32_t. all other pid values use int32_t, so it's
  // assumed to be safe to narrow-cast it.
  auto ppid = static_cast<int32_t>(event.pid());
  auto e = ProcessThreadTimeline::Event::Open(event.timestamp(), new_task.pid(),
                                              ppid);
  timeline->Append(e);
}

void BuildTimeline::AppendEvents(
    uint64_t ts,
    const protos::pbzero::ProcessTree::Decoder& tree,
    ProcessThreadTimeline* timeline) const {
  for (auto it = tree.processes(); it; ++it) {
    MarkOpen(ts, protos::pbzero::ProcessTree::Process::Decoder(*it), timeline);
  }

  for (auto it = tree.threads(); it; ++it) {
    MarkOpen(ts, protos::pbzero::ProcessTree::Thread::Decoder(*it), timeline);
  }
}

void BuildTimeline::AppendEvents(
    const protos::pbzero::FtraceEventBundle::Decoder& ftrace_events,
    ProcessThreadTimeline* timeline) const {
  for (auto it = ftrace_events.event(); it; ++it) {
    protos::pbzero::FtraceEvent::Decoder event(*it);

    if (event.has_task_newtask()) {
      MarkOpen(
          event,
          protos::pbzero::TaskNewtaskFtraceEvent::Decoder(event.task_newtask()),
          timeline);
      continue;
    }

    if (event.has_sched_process_free()) {
      MarkClose(event,
                protos::pbzero::SchedProcessFreeFtraceEvent::Decoder(
                    event.sched_process_free()),
                timeline);
      continue;
    }
  }
}

}  // namespace perfetto::trace_redaction
