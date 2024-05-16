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

#ifndef SRC_TRACE_REDACTION_ANNOTATE_CPU_OCCUPANCY_H_
#define SRC_TRACE_REDACTION_ANNOTATE_CPU_OCCUPANCY_H_

#include "src/trace_redaction/trace_redaction_framework.h"

namespace perfetto::trace_redaction {

// Adds CPU information to the timeline from:
//
//  1. ftrace waking events
//  2. comp sched events to
class AnnotateCpuOccupancy : public CollectPrimitive {
 public:
  base::Status Begin(Context*) const override;

  base::Status Collect(const protos::pbzero::TracePacket::Decoder&,
                       Context*) const override;

  base::Status End(Context*) const override;

 private:
  // Looks for cpu information from ftrace waking events and adds them to the
  // timeline. No-op if there are no waking events in the ftrace event.
  base::Status ConsumeFtraceEvent(protozero::Field field,
                                  ProcessThreadTimeline* timeline) const;

  // Looks for cpu information in compact sched events and adds them to the
  // timeline. No-op is there is no waking data in the comp sched event.
  base::Status ConsumeCompSched(protozero::Field field,
                                ProcessThreadTimeline* timeline) const;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_ANNOTATE_CPU_OCCUPANCY_H_
