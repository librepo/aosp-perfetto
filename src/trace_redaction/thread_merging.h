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

#ifndef SRC_TRACE_REDACTION_THREAD_MERGING_H_
#define SRC_TRACE_REDACTION_THREAD_MERGING_H_

#include "src/trace_redaction/redact_ftrace_events.h"
#include "src/trace_redaction/redact_sched_events.h"
#include "src/trace_redaction/trace_redaction_framework.h"

namespace perfetto::trace_redaction {

// Collection of strategies that MUST be used together to merge threads not
// connected to the target package.
//
//  SchedEventModifier
//
//    Used to change the pid and comm values for switch and waking events that
//    are not connected to the target package.
//
//    Used to re-assign ftrace event tasks that are not connected to the target
//    package. This will have little effect because the filter will remove most
//    (if not all) of this events.
//
//  SchedEventModifySwitchState
//
//    Used the change the prev_state values for pids not connected to the target
//    package.
//
//  SchedEventWakingFilter
//
//    Used to remove waking events that don't affect the target package.
//
//    Used to remove ftrace event tasks (e.g. task_newtask) that are not
//    connected to the target package.
//
//  FtraceEventFilter
//
//    No-op. Thread merging doesn't need or want to drop whole ftrace events.
//    To the rest of the system, that is an implementation detail, so the
//    interface is implemented anyways.
//
//  FtraceEventWriter
//
//    Used to remap pid values at the ftrace event level (not the tasks inside
//    of them).
//
class MergeThreads : public SchedEventModifier,
                     public SchedEventModifySwitchState,
                     public SchedEventWakingFilter,
                     public FtraceEventFilter,
                     public FtraceEventWriter {
 public:
  // Modifies waking and switch events. Pids that are not connected to the
  // target package, the pid will change to a synthetic thread and the comm
  // will be changed to a related value. Pids that are connectd to the target
  // package are left unchanged.
  base::Status Modify(const Context& context,
                      uint64_t ts,
                      int32_t cpu,
                      int32_t* pid,
                      std::string* comm) const override;

  // Modifies a switch event, changing the previous state when the pid is not
  // connected to the target package. This must be done to avoid thread states
  // from conflicting with each other (e.g. a sleeping thread overlapping with
  // a running thread).
  base::Status Modify(const Context& context,
                      uint64_t ts,
                      int32_t cpu,
                      int32_t prev_pid,
                      int64_t* prev_state) const override;

  // Tests if a pid, should be included in the trace. This is only used with
  // waking events. Switch events cannot be removed. If an event is for a pid
  // that's not connected to the target package, it will be removed.
  bool Includes(const Context& context,
                uint64_t ts,
                int32_t target) const override;

  bool Includes(const Context& context, protozero::Field event) const override;

  base::Status WriteTo(
      const Context& context,
      int32_t cpu,
      protozero::Field event,
      protos::pbzero::FtraceEventBundle* message) const override;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_THREAD_MERGING_H_
