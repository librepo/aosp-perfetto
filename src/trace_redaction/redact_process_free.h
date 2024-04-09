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

#include "src/trace_redaction/redact_ftrace_event.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"

#ifndef SRC_TRACE_REDACTION_REDACT_PROCESS_FREE_H_
#define SRC_TRACE_REDACTION_REDACT_PROCESS_FREE_H_

namespace perfetto::trace_redaction {

// Clears the comm field for all process free events. The timeline
// implementation assumes that the end time is exclusive. Process free
// events are one of the few ways a thread can end. This means that all process
// free event pids will not map back to the target package. Rather then using a
// fudge value push the event back in time (e.g. time - 1), all comm values will
// be dropped.
//
// There'll be relatively few process free events and thread names can be
// derived from previous events (e.g. thread sched events, new thread events,
// thread rename events, etc.), so the overall data loss will be minimal.
//
// BEFORE:
//
//    event {
//      timestamp: 6702094183863523
//      pid: 10                     <-- This doesn't matter
//      sched_process_free {
//        comm: "shell svc 7971"
//        pid: 7972                 <-- This pid matters
//        prio: 120
//      }
//    }
//
// AFTER:
//
//    event {
//      timestamp: 6702094183863523
//      pid: 10
//      sched_process_free {
//        pid: 7972
//        prio: 120
//      }
//    }
class RedactProcessFree : public FtraceEventRedaction {
 public:
  RedactProcessFree()
      : FtraceEventRedaction(
            protos::pbzero::FtraceEvent::kSchedProcessFreeFieldNumber) {}

  void Redact(const Context& context,
              const protos::pbzero::FtraceEvent::Decoder& event,
              protozero::ConstBytes bytes,
              protozero::Message* message) const override;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_REDACT_PROCESS_FREE_H_
