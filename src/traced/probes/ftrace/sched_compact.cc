/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/traced/probes/ftrace/sched_compact.h"

#include <stdint.h>

#include "protos/perfetto/trace/ftrace/sched.pbzero.h"
#include "src/traced/probes/ftrace/event_info_constants.h"
#include "src/traced/probes/ftrace/ftrace_config.h"

namespace perfetto {

bool SchedCompactSessionState::SetupSession(const FtraceConfig& config,
                                            const Event* switch_event) {
  using protos::pbzero::SchedSwitchFtraceEvent;

  if (!config.sched_compact().enabled()) {
    enabled_ = false;
    return true;  // ok
  }

  PERFETTO_DCHECK(switch_event);
  if (!switch_event) {
    enabled_ = false;
    return false;  // error
  }

  // Pre-parse the format of sched_switch, checking if our simplifying
  // assumptions about possible widths/signedness hold, and record the subset
  // of the format that will be used during reading.
  sched_switch_.event_id = switch_event->ftrace_event_id;

  // We make a compile-time buffer capacity decision based on the expected event
  // size per a set of pages. Check that the assumption holds.
  if (switch_event->size <
      SchedCompactBundleState::kMinSupportedSchedSwitchSize) {
    enabled_ = false;
    return false;  // error
  }

  bool prev_state_valid = false;
  bool next_pid_valid = false;
  bool next_prio_valid = false;
  bool next_comm_valid = false;
  for (const auto& field : switch_event->fields) {
    switch (field.proto_field_id) {
      case SchedSwitchFtraceEvent::kPrevStateFieldNumber:
        sched_switch_.prev_state_offset = field.ftrace_offset;
        sched_switch_.prev_state_type = field.ftrace_type;

        prev_state_valid = (field.ftrace_type == kFtraceInt32 ||
                            field.ftrace_type == kFtraceInt64);
        break;

      case SchedSwitchFtraceEvent::kNextPidFieldNumber:
        sched_switch_.next_pid_offset = field.ftrace_offset;
        sched_switch_.next_pid_type = field.ftrace_type;

        next_pid_valid = (field.ftrace_type == kFtracePid32);
        break;

      case SchedSwitchFtraceEvent::kNextPrioFieldNumber:
        sched_switch_.next_prio_offset = field.ftrace_offset;
        sched_switch_.next_prio_type = field.ftrace_type;

        next_prio_valid = (field.ftrace_type == kFtraceInt32);
        break;

      case SchedSwitchFtraceEvent::kNextCommFieldNumber:
        sched_switch_.next_comm_offset = field.ftrace_offset;

        next_comm_valid =
            (field.ftrace_type == kFtraceFixedCString &&
             field.ftrace_size == SchedCompactBundleState::kExpectedCommLength);
        break;
      default:
        break;
    }
  }

  if (!prev_state_valid || !next_pid_valid || !next_prio_valid ||
      !next_comm_valid) {
    PERFETTO_ELOG("unexpected sched_switch format");
    enabled_ = false;
    return false;  // error
  }

  // Compact format requested and configured.
  enabled_ = true;
  return true;  // ok
}

// Sanity check size of stack-allocated bundle state.
static_assert(sizeof(SchedCompactBundleState) <= 1 << 20,
              "SchedCompactBundleState excessively large (used on the stack).");

void SchedCompactBundleState::WriteAndReset(
    protos::pbzero::FtraceEventBundle* bundle) {
  // If we buffered at least one event (using the interner as a proxy),
  // write the state out.
  if (interned_switch_comms_size_ > 0) {
    auto compact_out = bundle->set_sched_compact();

    compact_out->set_switch_timestamp(switch_timestamp_);
    compact_out->set_switch_next_pid(switch_next_pid_);
    compact_out->set_switch_prev_state(switch_prev_state_);
    compact_out->set_switch_next_prio(switch_next_prio_);

    for (size_t i = 0; i < interned_switch_comms_size_; i++) {
      compact_out->add_switch_next_comm_table(interned_switch_comms_[i].data(),
                                              interned_switch_comms_[i].size());
    }
    compact_out->set_switch_next_comm_index(switch_next_comm_index_);
  }

  // Reset internal state.
  last_switch_timestamp_ = 0;
  switch_timestamp_.Reset();
  switch_next_pid_.Reset();
  switch_prev_state_.Reset();
  switch_next_prio_.Reset();
  switch_next_comm_index_.Reset();
  intern_buf_write_pos_ = 0;
  interned_switch_comms_size_ = 0;
}

}  // namespace perfetto
