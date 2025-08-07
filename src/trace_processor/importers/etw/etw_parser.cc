/*
 etw* Copyright (C) 2024 The Android Open Source Project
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

#include "src/trace_processor/importers/etw/etw_parser.h"
#include <cstdint>
#include <limits>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/sched_event_tracker.h"
#include "src/trace_processor/importers/common/thread_state_tracker.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"

#include "protos/perfetto/trace/etw/etw.pbzero.h"
#include "protos/perfetto/trace/etw/etw_event.pbzero.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

namespace {

using protozero::ConstBytes;

}  // namespace
EtwParser::EtwParser(TraceProcessorContext* context) : context_(context) {}

base::Status EtwParser::ParseEtwEvent(uint32_t cpu,
                                      int64_t ts,
                                      const TracePacketData& data) {
  using protos::pbzero::EtwTraceEvent;
  const TraceBlobView& event = data.packet;
  protos::pbzero::EtwTraceEvent::Decoder decoder(event.data(), event.length());

  if (decoder.has_c_switch()) {
    ParseCswitch(ts, cpu, decoder.c_switch());
  }

  if (decoder.has_ready_thread()) {
    ParseReadyThread(ts, decoder.ready_thread());
  }

  return base::OkStatus();
}

// Parses a CSwitch event, determining the reason for the context switch and
// pushing the results to the scheduler and thread state trackers.
void EtwParser::ParseCswitch(int64_t timestamp, uint32_t cpu, ConstBytes blob) {
  protos::pbzero::CSwitchEtwEvent::Decoder cs(blob);

  int32_t old_thread_state = cs.old_thread_state();
  uint8_t wait_reason = static_cast<uint8_t>(cs.old_thread_wait_reason());

  uint32_t old_thread_id = cs.old_thread_id();
  uint32_t new_thread_id = cs.new_thread_id();

  StringId end_state_str_id;
  switch (old_thread_state) {
    // A thread in the "Waiting" state blocked voluntarily. We parse the
    // specific wait_reason to provide detailed context.
    case 5: {
      StringId reason_str_id = WaitReasonToStringId(context_, wait_reason);
      char buffer[64];
      base::snprintf(buffer, sizeof(buffer), "Waiting (%s)",
                     context_->storage->GetString(reason_str_id).c_str());
      end_state_str_id =
          context_->storage->InternString(base::StringView(buffer));
      break;
    }
    // A thread in "Ready" or "Standby" state is able to run but was
    // forced off the CPU by the scheduler (i.e., preempted).
    case 1:
    case 3: {
      end_state_str_id = context_->storage->InternString("Preempted");
      break;
    }
    // For all other states, use the generic state name as a fallback.
    default: {
      end_state_str_id = TaskStateToStringId(old_thread_state);
      break;
    }
  }

  PushSchedSwitch(cpu, timestamp, old_thread_id, end_state_str_id,
                  new_thread_id, cs.new_thread_priority());
}

void EtwParser::ParseReadyThread(int64_t timestamp, ConstBytes blob) {
  protos::pbzero::ReadyThreadEtwEvent::Decoder rt(blob);
  UniqueTid utid =
      context_->process_tracker->GetOrCreateThread(rt.t_thread_id());
  ThreadStateTracker::GetOrCreate(context_)->PushWakingEvent(timestamp, utid,
                                                             utid);
}

// Updates scheduler tables with a single context switch event. This function
// closes the slice for the outgoing thread and starts a new one for the
// incoming thread.
void EtwParser::PushSchedSwitch(uint32_t cpu,
                                int64_t ts,
                                uint32_t prev_tid,
                                StringId prev_state_string_id uint32_t next_tid,
                                int32_t next_prio) {
  UniqueTid prev_utid = context_->process_tracker->GetOrCreateThread(prev_tid);
  UniqueTid next_utid = context_->process_tracker->GetOrCreateThread(next_tid);

  auto* pending_sched = sched_event_state_.GetPendingSchedInfoForCpu(cpu);
  uint32_t pending_slice_idx = pending_sched->pending_slice_storage_idx;

  if (pending_slice_idx < std::numeric_limits<uint32_t>::max()) {
    if (PERFETTO_LIKELY(prev_tid == pending_sched->last_pid)) {
      context_->sched_event_tracker->ClosePendingSlice(pending_slice_idx, ts,
                                                       prev_state_string_id);
    } else {
      context_->storage->IncrementStats(stats::mismatched_sched_switch_tids);
    }
  }

  auto new_slice_idx = context_->sched_event_tracker->AddStartSlice(
      cpu, ts, next_utid, next_prio);

  pending_sched->pending_slice_storage_idx = new_slice_idx;
  pending_sched->last_pid = next_tid;
  pending_sched->last_utid = next_utid;
  pending_sched->last_prio = next_prio;

  ThreadStateTracker::GetOrCreate(context_)->PushSchedSwitchEvent(
      ts, cpu, prev_utid, prev_state_string_id, next_utid);
}

StringId EtwParser::TaskStateToStringId(int64_t task_state_int) {
  const auto state = static_cast<uint8_t>(task_state_int);
  // Mapping for the different Etw states with their string description.
  std::map<uint8_t, base::StringView> etw_states_map = {
      {0x00, "Initialized"},     // INITIALIZED
      {0x01, "R"},               // READY
      {0x02, "Running"},         // RUNNING
      {0x03, "Stand By"},        // STANDBY
      {0x04, "T"},               // TERMINATED
      {0x05, "Waiting"},         // WAITING
      {0x06, "Transition"},      // TRANSITION
      {0x07, "Deferred Ready"},  // DEFERRED_READY
  };

  return etw_states_map.find(state) != etw_states_map.end()
             ? context_->storage->InternString(etw_states_map[state])
             : kNullStringId;
}

// Translates a Windows ETW wait reason enum to a string.
// See: https://learn.microsoft.com/en-us/windows/win32/etw/cswitch
StringId WaitReasonToStringId(TraceProcessorContext* context, uint8_t reason) {
  static const std::map<uint8_t, base::StringView> kWaitReasonMap = {
      {0, "Executive"},
      {1, "FreePage"},
      {2, "PageIn"},
      {3, "PoolAllocation"},
      {4, "DelayExecution"},
      {5, "Suspended"},
      {6, "UserRequest"},
      {7, "WrExecutive"},
      {8, "WrFreePage"},
      {9, "WrPageIn"},
      {10, "WrPoolAllocation"},
      {11, "WrDelayExecution"},
      {12, "WrSuspended"},
      {13, "WrUserRequest"},
      {14, "WrEventPair"},
      {15, "WrQueue"},
      {16, "WrLpcReceive"},
      {17, "WrLpcReply"},
      {18, "WrVirtualMemory"},
      {19, "WrPageOut"},
      {20, "WrRendezvous"},
      {21, "WrKeyedEvent"},
      {22, "WrTerminated"},
      {23, "WrProcessInSwap"},
      {24, "WrCpuRateControl"},
      {25, "WrCalloutStack"},
      {26, "WrKernel"},
      {27, "WrResource"},
      {28, "WrPushLock"},
      {29, "WrMutex"},
      {30, "WrQuantumEnd"},
      {31, "WrDispatchInt"},
      {32, "WrPreempted"},
      {33, "WrYieldExecution"},
      {34, "WrFastMutex"},
      {35, "WrGuardedMutex"},
      {36, "WrRundown"},
  };

  auto it = kWaitReasonMap.find(reason);
  if (it == kWaitReasonMap.end()) {
    return context->storage->InternString("Unknown");
  }
  return context->storage->InternString(it->second);
}

}  // namespace trace_processor
}  // namespace perfetto
