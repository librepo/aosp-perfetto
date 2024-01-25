//
// Created by vaage on 1/23/24.
//

#include "build_timeline.h"

#include "include/perfetto/base/status.h"
#include "include/perfetto/protozero/field.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"
#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "protos/perfetto/trace/ftrace/task.pbzero.h"
#include "protos/perfetto/trace/ps/process_tree.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {

namespace {

/**
 * Use ProcessTree_Process and ProcessTree_Thread to open spans in `Timeline`.
 */
void ConsumeProcessTree(uint64_t packet_ts,
                        const protozero::ConstBytes& tree,
                        Timeline* timeline) {
  const protos::pbzero::ProcessTree_Decoder process_tree_decoder(tree);

  if (process_tree_decoder.has_processes()) {
    // Push all processes.
    for (auto process_it = process_tree_decoder.processes(); process_it;
         ++process_it) {
      protos::pbzero::ProcessTree_Process_Decoder process_decoder(*process_it);

      timeline->Open(process_decoder.pid(), process_decoder.ppid(),
                     process_decoder.uid(), packet_ts, std::nullopt);
    }
  }

  if (process_tree_decoder.has_threads()) {
    // Push all threads.
    for (auto thread_it = process_tree_decoder.threads(); thread_it;
         ++thread_it) {
      protos::pbzero::ProcessTree_Thread_Decoder thread_decoder(*thread_it);
      timeline->Open(thread_decoder.tid(), thread_decoder.tgid(), std::nullopt,
                     packet_ts, std::nullopt);
    }
  }
}

/**
 * Use NewTask and ProcessFree events to open and close spans in `timeline`.
 */
void ConsumeFtraceEvent(uint64_t packet_ts,
                        const protozero::ConstBytes& event,
                        Timeline* timeline) {
  const protos::pbzero::FtraceEvent_Decoder ftrace_event_decoder(event);

  // Old pid going offline
  if (ftrace_event_decoder.has_sched_process_free()) {
    const protos::pbzero::SchedProcessFreeFtraceEvent_Decoder free_event(
        ftrace_event_decoder.sched_process_free());
    timeline->Close(ftrace_event_decoder.timestamp(), free_event.pid());
  }

  // A new pid coming online.
  if (ftrace_event_decoder.has_task_newtask()) {
    // The event's pid starts the new task, so the event's pid is the ppid and
    // the new task's pid is the new pid.
    const auto ppid = static_cast<int32_t>(ftrace_event_decoder.pid());
    const auto event_ts = ftrace_event_decoder.timestamp();

    const protos::pbzero::TaskNewtaskFtraceEvent_Decoder new_task_event(
        ftrace_event_decoder.task_newtask());
    timeline->Open(new_task_event.pid(), ppid, std::nullopt, packet_ts,
                   event_ts);
  }
}

/**
 * Wrapper around `ConsumeFtraceEvent`, making it easier for `Invoke` to operate
 * across all `SchedProcessFreeFtraceEvent` and `TaskNewtaskFtraceEvent`.
 */
void ConsumeFtraceEvents(uint64_t packet_ts,
                         const protozero::ConstBytes& events,
                         Timeline* timeline) {
  const protos::pbzero::FtraceEventBundle_Decoder ftrace_event_bundle_decoder(
      events);

  if (ftrace_event_bundle_decoder.has_event()) {
    for (auto event_it = ftrace_event_bundle_decoder.event(); event_it;
         ++event_it) {
      ConsumeFtraceEvent(packet_ts, *event_it, timeline);
    }
  }
}

}  // namespace

base::Status BuildTimeline::Invoke(
    const protos::pbzero::Trace::Decoder& trace_decoder,
    Context* context) const {
  if (context->general_timeline_ != nullptr) {
    return base::ErrStatus(
        "Cannot build the timeline - timeline already exists.");
  }

  auto timeline = std::make_unique<Timeline>();

  for (auto trace_packet_it = trace_decoder.packet(); trace_packet_it;
       ++trace_packet_it) {
    protos::pbzero::TracePacket_Decoder trace_packet_decoder(*trace_packet_it);

    if (trace_packet_decoder.has_process_tree()) {
      ConsumeProcessTree(trace_packet_decoder.timestamp(),
                         trace_packet_decoder.process_tree(), timeline.get());
    }

    if (trace_packet_decoder.has_ftrace_events()) {
      ConsumeFtraceEvents(trace_packet_decoder.timestamp(),
                          trace_packet_decoder.ftrace_events(), timeline.get());
    }
  }
  
  timeline->Flush();

  context->general_timeline_ = std::move(timeline);

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
