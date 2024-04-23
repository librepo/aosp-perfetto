/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include "src/trace_processor/importers/common/thread_state_tracker.h"

#include <cstdint>
#include <optional>

#include "perfetto/base/logging.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

using RowReference = tables::ThreadStateTable::RowReference;
using RowNumber = tables::ThreadStateTable::RowNumber;

ThreadStateTracker::ThreadStateTracker(TraceProcessorContext* context)
    : storage_(context->storage.get()),
      context_(context),
      running_string_id_(storage_->InternString("Running")),
      runnable_string_id_(storage_->InternString("R")),
      runnable_preempted_string_id_(storage_->InternString("R+")) {}

ThreadStateTracker::~ThreadStateTracker() = default;

// TODO: make a note of b/186509316 for concurrent sched?
// Looks like a kernel bug or data loss though.
// TODO: removed the "data_loss_cond" codepath that was mostly there for early
// trace events, where a speculatively opened runnable slice disagreed with the
// first switch-out seen on a cpu. dur=-1 is hacky anyway, can we do better
// while still keeping the row inserted? Note that we can't wait for stable
// sched across all cpus since that's too pessimistic.
void ThreadStateTracker::PushSchedSwitchEvent(int64_t event_ts,
                                              uint32_t cpu,
                                              UniqueTid prev_utid,
                                              StringId prev_state,
                                              UniqueTid next_utid) {
  // Switch out:

  // Special case: remember the switch-out state for a to-be-resolved wakeup.
  // Some kernels will record a blocked prev_state, some will instead observe
  // that the thread is already runnable, but it's not important to us here.
  // TODO: in fact, we never use the state, it could be a bool for "have seen
  // switch-out".
  auto* prev_unresolved_wakeup = unresolved_wakeups_.Find(prev_utid);
  if (prev_unresolved_wakeup) {
    PERFETTO_DCHECK(!prev_unresolved_wakeup->next_switch_out_state.has_value());
    prev_unresolved_wakeup->next_switch_out_state = prev_state;
  }

  ClosePendingState(event_ts, prev_utid);
  AddOpenState(event_ts, prev_utid, prev_state);

  // Switch in:

  // Special case: disambiguating the case where the last wakeup raced against
  // the last time "next_utid" descheduled.
  auto* next_unresolved_wakeup = unresolved_wakeups_.Find(next_utid);
  if (next_unresolved_wakeup) {
    // retroactively modify the state since the last switch-out to runnable
    RowReference pending_row =
        RowNumToRef(pending_states_[next_utid]->pending_row);
    pending_row.set_state(runnable_string_id_);

    // These columns might be unset depending on which events are being
    // recorded, and various edge cases:
    const UnresolvedWakeup& uw = *next_unresolved_wakeup;
    if (uw.waker_utid.has_value())
      pending_row.set_waker_utid(*uw.waker_utid);
    if (uw.waker_id.has_value())
      pending_row.set_waker_id(*uw.waker_id);
    if (uw.waker_irq_context.has_value())
      pending_row.set_irq_context(*uw.waker_irq_context);
    if (uw.io_wait.has_value())
      pending_row.set_io_wait(*uw.io_wait);
    if (uw.blocked_function.has_value())
      pending_row.set_blocked_function(*uw.blocked_function);

    unresolved_wakeups_.Erase(next_utid);
  }

  ClosePendingState(event_ts, next_utid);
  AddOpenState(event_ts, next_utid, running_string_id_, cpu);
}

void ThreadStateTracker::PushWakingEvent(int64_t event_ts,
                                         UniqueTid utid,
                                         UniqueTid waker_utid,
                                         std::optional<uint16_t> common_flags) {
  // No pending state -> just open a runnable slice.
  if (!HasPendingThreadState(utid)) {
    AddOpenState(event_ts, utid, runnable_string_id_, std::nullopt, waker_utid,
                 common_flags);
    return;
  }

  RowReference pending_row = RowNumToRef(pending_states_[utid]->pending_row);
  auto* unresolved_wakeup = unresolved_wakeups_.Find(utid);

  // common case
  if (IsBlocked(pending_row.state()) && !unresolved_wakeup) {
    ClosePendingState(event_ts, utid);
    AddOpenState(event_ts, utid, runnable_string_id_, /*cpu=*/std::nullopt,
                 waker_utid, common_flags);
    return;
  } else if (!unresolved_wakeup) {
    // Wakeup against a running thread (TODO: be more specific on IsRunning vs
    // IsBlocked).
    // TODO: dedupe code
    UnresolvedWakeup uw = {};
    uw.waker_utid = waker_utid;
    uw.waker_id = PendingRowId(waker_utid);
    uw.waker_irq_context =
        common_flags.has_value()
            ? std::make_optional(bool(CommonFlagsToIrqContext(*common_flags)))
            : std::nullopt;

    unresolved_wakeups_.Insert(utid, uw);
    return;
  } else {  // unresolved wakeup
    if (!unresolved_wakeup->next_switch_out_state.has_value()) {
      // We're still inside the running span. keep unresolved_wakeup, previous
      // waking was against a running thread that didn't deschedule, and this
      // wakeup is racing against a deschedule (or also spurious).

      // This event is now the cause of the unresolved wakeup.
      UnresolvedWakeup uw = {};
      uw.waker_utid = waker_utid;
      uw.waker_id = PendingRowId(waker_utid);
      uw.waker_irq_context =
          common_flags.has_value()
              ? std::make_optional(bool(CommonFlagsToIrqContext(*common_flags)))
              : std::nullopt;

      *unresolved_wakeup = uw;
      return;
    }
    // unresolved -> waking, so the unresolved wakeup was spurious and can be
    // thrown away (keeping switch-out state)
    unresolved_wakeups_.Erase(utid);

    ClosePendingState(event_ts, utid);
    AddOpenState(event_ts, utid, runnable_string_id_, /*cpu=*/std::nullopt,
                 waker_utid, common_flags);
    return;
  }
}

void ThreadStateTracker::PushNewTaskEvent(int64_t event_ts,
                                          UniqueTid utid,
                                          UniqueTid waker_utid) {
  AddOpenState(event_ts, utid, runnable_string_id_, /*cpu=*/std::nullopt,
               waker_utid);
}

// TODO: (!) check against unresolved_wakeups_ and fill in blocked_reason there
// (not bothering for prototype).
void ThreadStateTracker::PushBlockedReason(
    UniqueTid utid,
    bool io_wait,
    std::optional<StringId> blocked_function) {
  if (!HasPendingThreadState(utid))
    return;

  // sched_blocked_reason is emitted right after sched_waking (in
  // |try_to_wake_up|), so we have already transitioned the thread_state into
  // "Running", and instead need to modify the blocked slice before that.
  auto blocked_row_number = pending_states_[utid]->last_blocked_row;
  if (!blocked_row_number.has_value())
    return;

  RowReference blocked_row = RowNumToRef(blocked_row_number.value());
  blocked_row.set_io_wait(io_wait);
  if (blocked_function.has_value()) {
    blocked_row.set_blocked_function(*blocked_function);
  }
}

// TODO: consider merging ClosePendingState with this, and maybe writing
// separate specialised functions for different types of transitions, e.g.
// blocked->{woken/running}, woken->running, running->{blocked/runnable}. Right
// now this is doing some work that belongs more to PushWakingEvent.
void ThreadStateTracker::AddOpenState(int64_t ts,
                                      UniqueTid utid,
                                      StringId state,
                                      std::optional<uint16_t> cpu,
                                      std::optional<UniqueTid> waker_utid,
                                      std::optional<uint16_t> common_flags) {
  // The idle (swapper) thread is implicit and might be "running" on multiple
  // cpus at once, there is no reasonable thread state representation for it.
  if (utid == context_->process_tracker->swapper_utid())
    return;

  // Insert row with unfinished state
  tables::ThreadStateTable::Row row;
  row.ts = ts;
  row.cpu = cpu;
  row.waker_utid = waker_utid;
  row.dur = -1;
  row.utid = utid;
  row.state = state;
  row.machine_id = context_->machine_id();
  if (common_flags.has_value()) {
    row.irq_context = CommonFlagsToIrqContext(*common_flags);
  }

  if (waker_utid.has_value() && HasPendingThreadState(*waker_utid)) {
    RowReference waker_row =
        RowNumToRef(pending_states_[*waker_utid]->pending_row);

    // We expect all wakers to be Running. But there are 2 cases where this
    // might not be true:
    // 1. At the start of a trace the 'waker CPU' has not yet started
    // emitting events.
    // 2. Data loss.
    if (IsRunning(waker_row.state())) {
      row.waker_id = std::make_optional(waker_row.id());
    }
  }

  RowNumber row_num =
      storage_->mutable_thread_state_table()->Insert(row).row_number;

  if (utid >= pending_states_.size()) {
    pending_states_.resize(utid + 1);
  }

  if (!pending_states_[utid].has_value()) {
    pending_states_[utid] = RelatedRows{std::nullopt, row_num};
  }

  if (IsRunning(state)) {
    pending_states_[utid] = RelatedRows{std::nullopt, row_num};
  } else if (IsBlocked(state)) {
    pending_states_[utid] = RelatedRows{row_num, row_num};
  } else /* if (IsRunnable(state)) */ {
    pending_states_[utid]->pending_row = row_num;
  }
}

uint32_t ThreadStateTracker::CommonFlagsToIrqContext(uint32_t common_flags) {
  // If common_flags contains TRACE_FLAG_HARDIRQ | TRACE_FLAG_SOFTIRQ, wakeup
  // was emitted in interrupt context. See:
  // https://cs.android.com/android/kernel/superproject/+/common-android-mainline:common/include/linux/trace_events.h
  // TODO(rsavitski): we could also include TRACE_FLAG_NMI for a complete
  // "interrupt context" meaning. But at the moment it's not necessary as this
  // is used for sched_waking events, which are not emitted from NMI contexts.
  return common_flags & (0x08 | 0x10) ? 1 : 0;
}

void ThreadStateTracker::ClosePendingState(int64_t end_ts, UniqueTid utid) {
  if (!HasPendingThreadState(utid))
    return;
  RowReference pending_row = RowNumToRef(pending_states_[utid]->pending_row);
  pending_row.set_dur(end_ts - pending_row.ts());
}

bool ThreadStateTracker::IsRunning(StringId state) {
  return state == running_string_id_;
}

bool ThreadStateTracker::IsRunnable(StringId state) {
  return state == runnable_string_id_ || state == runnable_preempted_string_id_;
}

bool ThreadStateTracker::IsBlocked(StringId state) {
  return !(IsRunnable(state) || IsRunning(state));
}

}  // namespace trace_processor
}  // namespace perfetto
