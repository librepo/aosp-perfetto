#include "primitive.h"

#include "protos/perfetto/trace/android/packages_list.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.gen.h"
#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.gen.h"
#include "protos/perfetto/trace/trace.gen.h"
#include "protos/perfetto/trace/trace_packet.gen.h"

namespace perfetto::trace_redaction {
namespace {

bool DropPackets(const protos::gen::FtraceEvent& event) {
  // TODO: Add the following binder keep to `keep`. Right no they are
  //  dropped because they can/will contain sensitive information but there are
  //  no additional redaction applied to them.
  //
  //    event.has_binder_lock()
  //    event.has_binder_locked()
  //    event.has_binder_set_priority()
  //    event.has_binder_transaction()
  //    event.has_binder_transaction_received()
  //    event.has_binder_unlock()

  // TODO: Add the print field to `keep`. While print keep contain
  //  significant information (i.e. slices, LMK events), they contain freeform
  //  strings and therefore contain sensitive information. Until there are
  //  additional redaction available, they are dropped. One option is to run
  //  print statements through a regex expression and modifying them to
  //  retain important information but removing sensitive information.
  //
  //    event.has_print()

  const auto keep = {event.has_cpu_frequency(),
                     event.has_cpu_idle(),
                     event.has_dma_heap_stat(),
                     event.has_ion_buffer_create(),
                     event.has_ion_buffer_destroy(),
                     event.has_ion_heap_grow(),
                     event.has_ion_heap_shrink(),
                     event.has_ion_stat(),
                     event.has_rss_stat(),
                     event.has_rss_stat_throttled(),
                     event.has_sched_blocked_reason(),
                     event.has_sched_process_free(),
                     event.has_sched_switch(),
                     event.has_sched_waking(),
                     event.has_suspend_resume(),
                     event.has_task_newtask(),
                     event.has_task_rename()};

  return std::find(keep.begin(), keep.end(), true) == keep.end();
}

}  // namespace

base::Status DropFtracePackets(Context* context, protos::gen::Trace* trace) {
  std::ignore = context;

  for (auto& packet : *trace->mutable_packet()) {
    if (packet.has_ftrace_events()) {
      auto* bundle = packet.mutable_ftrace_events();
      auto* events = bundle->mutable_event();

      std::ignore = std::remove_if(events->begin(), events->end(), DropPackets);
    }
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
