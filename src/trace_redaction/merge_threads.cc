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

#include "src/trace_redaction/merge_threads.h"
#include "src/trace_redaction/proto_util.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"

namespace perfetto::trace_redaction {

// SchedEventModifier
void MergeThreads::Modify(const Context& context,
                          uint64_t ts,
                          int32_t cpu,
                          int32_t* pid,
                          std::string* comm) const {
  // Do not change system events. If these are modified, scheduling information
  // gets corrupted.

  if (*pid == 0 ||
      context.timeline->PidConnectsToUid(ts, *pid, *context.package_uid)) {
    return;
  }

  *pid = context.synthetic_process->RunningOn(cpu);
  comm->assign("cpu_thread");

  return;
}

// FtraceEventFilter
bool MergeThreads::Includes(const Context&, protozero::Field) const {
  return true;
}

// FtraceEventWriter
void MergeThreads::Modify(
    const Context& context,
    const protos::pbzero::FtraceEventBundle::Decoder& bundle,
    protozero::Field event,
    protos::pbzero::FtraceEventBundle* message) const {
  PERFETTO_DCHECK(event.id() ==
                  protos::pbzero::FtraceEventBundle::kEventFieldNumber);
  protos::pbzero::FtraceEvent::Decoder decoder(event.as_bytes());

  // There another primitive that verifies the trace, it should be safe to
  // assume these values exist.
  PERFETTO_DCHECK(decoder.has_pid());
  PERFETTO_DCHECK(decoder.has_timestamp());

  auto pid = static_cast<int32_t>(decoder.pid());

  // Avoid re-mapping system threads (pid 0). These pids have special uses (e.g.
  // cpu_idle) and if re-mapped, important structures break (e.g. remapping
  // cpu_idle's pid breaks scheduling).
  //
  // TODO(vaage): Are there other system pids or system-like pids that should
  // by-pass the package check?
  if (!pid || context.timeline->PidConnectsToUid(decoder.timestamp(), pid,
                                                 *context.package_uid)) {
    proto_util::AppendField(event, message);
    return;
  }

  auto cpu = static_cast<int32_t>(bundle.cpu());
  auto synth_pid =
      static_cast<uint32_t>(context.synthetic_process->RunningOn(cpu));

  auto* event_message = message->add_event();

  protozero::ProtoDecoder fields(event.as_bytes());

  for (auto it = fields.ReadField(); it.valid(); it = fields.ReadField()) {
    if (it.id() == protos::pbzero::FtraceEvent::kPidFieldNumber) {
      event_message->set_pid(synth_pid);
    } else {
      proto_util::AppendField(it, event_message);
    }
  }
}

}  // namespace perfetto::trace_redaction
