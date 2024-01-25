//
// Created by vaage on 1/23/24.
//

#ifndef SRC_TRACE_REDACTION_PRIMITIVES_BUILD_TIMELINE_BUILD_TIMELINE_H_
#define SRC_TRACE_REDACTION_PRIMITIVES_BUILD_TIMELINE_BUILD_TIMELINE_H_

#include "../../framework/build_primitive.h"
#include "../../framework/context.h"

namespace perfetto::trace_redaction {

/**
 * Traverses the whole trace and builds a timeline denotes when each process was
 * active and what pid it was running under.
 */
class BuildTimeline final : public BuildPrimitive {
 public:
  base::Status Invoke(const protos::pbzero::Trace::Decoder& trace_decoder,
                      Context* context) const override;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_PRIMITIVES_BUILD_TIMELINE_BUILD_TIMELINE_H_
