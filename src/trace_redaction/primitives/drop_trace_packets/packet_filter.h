#ifndef SRC_TRACE_REDACTION_PRIMITIVES_DROP_TRACE_PACKETS_PACKET_FILTER_H_
#define SRC_TRACE_REDACTION_PRIMITIVES_DROP_TRACE_PACKETS_PACKET_FILTER_H_

#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto::trace_redaction {
namespace {

using TracePacket_Decoder = protos::pbzero::TracePacket_Decoder;

}  // namespace

bool ShouldIncludePacket(const TracePacket_Decoder& packet);

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_PRIMITIVES_DROP_TRACE_PACKETS_PACKET_FILTER_H_
