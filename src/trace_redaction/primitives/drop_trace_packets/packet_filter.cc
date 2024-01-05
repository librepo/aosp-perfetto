#include "packet_filter.h"

#include <algorithm>

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

using TracePacket_Decoder = protos::pbzero::TracePacket_Decoder;

}  // namespace

bool ShouldIncludePacket(const TracePacket_Decoder& packet) {
  const auto keep = {packet.has_process_tree(),
                     packet.has_process_stats(),
                     packet.has_clock_snapshot(),
                     packet.has_sys_stats(),
                     packet.has_trace_config(),
                     packet.has_trace_stats(),
                     packet.has_system_info(),
                     packet.has_trigger(),
                     packet.has_cpu_info(),
                     packet.has_service_event(),
                     packet.has_initial_display_state(),
                     packet.has_frame_timeline_event(),
                     packet.has_android_system_property(),
                     packet.has_synchronization_marker(),
                     packet.has_ftrace_events()};

  return std::find(keep.begin(), keep.end(), true) != keep.end();
}

}  // namespace perfetto::trace_redaction
