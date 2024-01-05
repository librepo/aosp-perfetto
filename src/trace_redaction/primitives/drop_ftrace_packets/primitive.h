#ifndef SRC_TRACE_REDACTION_PRIMITIVES_DROP_FTRACE_PACKETS_PRIMITIVE_H_
#define SRC_TRACE_REDACTION_PRIMITIVES_DROP_FTRACE_PACKETS_PRIMITIVE_H_

#include "../../framework/context.h"
#include "../../framework/primitive.h"
#include "perfetto/base/status.h"
#include "protos/perfetto/trace/trace.gen.h"

namespace perfetto::trace_redaction {

/**
 * A broad-phase filter that operations across all ftrace packets. Packets that
 * pass this filter are subject to later filtering and modification.
 */
base::Status DropFtracePackets(Context*, protos::gen::Trace*);

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_PRIMITIVES_DROP_FTRACE_PACKETS_PRIMITIVE_H_
