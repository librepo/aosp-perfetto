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

#include "src/trace_redaction/thread_merging.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "src/trace_redaction/proto_util.h"

namespace perfetto::trace_redaction {

// SchedEventModifier
base::Status MergeThreads::Modify(const Context& context,
                                  uint64_t ts,
                                  int32_t cpu,
                                  int32_t* pid,
                                  std::string* comm) const {
  if (context.timeline->PidConnectsToUid(ts, *pid, *context.package_uid)) {
    return base::OkStatus();
  }

  *pid = context.synthetic_threads->RunningOn(cpu).asInt32();
  comm->assign("cpu_thread");

  return base::OkStatus();
}

// SchedEventModifySwitchState
base::Status MergeThreads::Modify(const Context& context,
                                  uint64_t ts,
                                  int32_t,
                                  int32_t prev_pid,
                                  int64_t* prev_state) const {
  if (context.timeline->PidConnectsToUid(ts, prev_pid, *context.package_uid)) {
    return base::OkStatus();
  }

  // TODO(vaage): I think this is a safe value to use. Is it the right value
  // (maybe runnable)?
  *prev_state = 0;

  return base::OkStatus();
}

// SchedEventWakingFilter
bool MergeThreads::Includes(const Context& context,
                            uint64_t ts,
                            int32_t target) const {
  PERFETTO_DCHECK(context.timeline);
  PERFETTO_DCHECK(context.package_uid.has_value());

  return context.timeline->PidConnectsToUid(ts, target, *context.package_uid);
}

// FtraceEventFilter
bool MergeThreads::Includes(const Context&, protozero::Field) const {
  return true;
}

// FtraceEventWriter
base::Status MergeThreads::WriteTo(
    const Context& context,
    int32_t cpu,
    protozero::Field event,
    protos::pbzero::FtraceEventBundle* message) const {
  PERFETTO_DCHECK(event.id() ==
                  protos::pbzero::FtraceEventBundle::kEventFieldNumber);
  protozero::ProtoDecoder decoder(event.as_bytes());

  auto pid = decoder.FindField(protos::pbzero::FtraceEvent::kPidFieldNumber);
  if (!pid.valid()) {
    return base::ErrStatus("MergeThreads: missing field FtraceEvent::kPid");
  }

  auto ts =
      decoder.FindField(protos::pbzero::FtraceEvent::kTimestampFieldNumber);
  if (!ts.valid()) {
    return base::ErrStatus(
        "MergeThreads: missing field FtraceEvent::kTimestamp");
  }

  // Allow system threads to pass without modification. This is important
  // because events like cpu_idle are system events.
  //
  // TODO(vaage): Are there other system pids or system-like pids that should
  // by-pass the package check?
  if (pid.as_int32() == 0) {
    proto_util::AppendField(event, message);
    return base::OkStatus();
  }

  if (context.timeline->PidConnectsToUid(ts.as_uint64(), pid.as_int32(), *context.package_uid)) {
    proto_util::AppendField(event, message);
    return base::OkStatus();
  }

  auto synth_pid = context.synthetic_threads->RunningOn(cpu);

  auto* event_message = message->add_event();

  for (auto it = decoder.ReadField(); it.valid(); it = decoder.ReadField()) {
    if (it.id() == pid.id()) {
      event_message->set_pid(synth_pid.asUint32());
    } else {
      proto_util::AppendField(it, event_message);
    }
  }

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
