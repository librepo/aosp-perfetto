#include "src/trace_processor/importers/ftrace/thread_state_tracker.h"

#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {
ThreadStateTracker::ThreadStateTracker(TraceProcessorContext* context)
    : context_(context),
      running_string_id_(context->storage->InternString("Running")),
      runnable_string_id_(context->storage->InternString("R")) {}
ThreadStateTracker::~ThreadStateTracker() = default;

void ThreadStateTracker::PushSchedSwitchEvent(int64_t event_ts,
                                              uint32_t cpu,
                                              UniqueTid prev_utid,
                                              StringId prev_state,
                                              UniqueTid next_utid) {
  // Code related to previous utid. If the thread wasn't running before we know
  // we lost data and should close the slice accordingly.
  bool data_loss_cond =
      UtidInPrevRowNumbers(prev_utid) &&
      !IsRunning(RowNumToRef(prev_row_numbers_for_thread_[prev_utid]->last_row)
                     .state());
  if (data_loss_cond) {
    ClosePendingState(event_ts, prev_utid, true);
  } else {
    ClosePendingState(event_ts, prev_utid);
  }
  AddOpenState(event_ts, prev_utid, prev_state);

  // Code related to next utid.
  // Due to forced migration, it is possible for the same thread to be
  // scheduled on different CPUs at the same time.
  // We work around this problem by truncating the previous state to the start
  // of this state and starting the next state normally.
  // See b/186509316 for details and an example on when this happens.
  ClosePendingState(event_ts, next_utid);
  AddOpenState(event_ts, next_utid, running_string_id_, cpu);
}

void ThreadStateTracker::PushWakingEvent(int64_t event_ts,
                                         UniqueTid utid,
                                         UniqueTid waker_utid) {
  // Only open new runnable state if thread already has a state.
  if (!UtidInPrevRowNumbers(utid)) {
    return;
  }
  auto last_row_ref = RowNumToRef(prev_row_numbers_for_thread_[utid]->last_row);

  // Occasionally, it is possible to get a waking event for a thread
  // which is already in a runnable state. When this happens (or if the thread
  // is running), we just ignore the waking event. See b/186509316 for details
  // and an example on when this happens. Only blocked events can be waken up.
  if (!IsBlocked(last_row_ref.state())) {
    return;
  }

  // Close the sleeping state and open runnable state.
  ClosePendingState(event_ts, utid);
  AddOpenState(event_ts, utid, runnable_string_id_, base::nullopt, waker_utid);
}

void ThreadStateTracker::PushBlockedReason(
    UniqueTid utid,
    base::Optional<bool> io_wait,
    base::Optional<StringId> blocked_function) {
  // Return if there is no state, as there is no blocked reason available.
  if (!UtidInPrevRowNumbers(utid))
    return;

  // Return if no state is currently blocked.
  auto row_number = prev_row_numbers_for_thread_[utid]->last_blocked_row;
  if (!row_number.has_value())
    return;

  auto row_reference =
      RowNumToRef(prev_row_numbers_for_thread_[utid]->last_blocked_row.value());
  if (io_wait.has_value()) {
    row_reference.set_io_wait(*io_wait);
  }
  if (blocked_function.has_value()) {
    row_reference.set_blocked_function(*blocked_function);
  }
}

void ThreadStateTracker::AddOpenState(int64_t ts,
                                      UniqueTid utid,
                                      StringId state,
                                      base::Optional<uint32_t> cpu,
                                      base::Optional<UniqueTid> waker_utid) {
  // Don't insert UTID = 0 because it is not a proper thread.
  if (utid == 0)
    return;

  // Insert row with unfinished state
  tables::ThreadStateTable::Row row;
  row.ts = ts;
  row.cpu = cpu;
  row.waker_utid = waker_utid;
  row.dur = -1;
  row.utid = utid;
  row.state = state;
  auto row_num =
      context_->storage->mutable_thread_state_table()->Insert(row).row_number;

  if (prev_row_numbers_for_thread_.size() <= utid) {
    prev_row_numbers_for_thread_.resize(utid + 1);
    prev_row_numbers_for_thread_[utid] = RelatedRows{base::nullopt, row_num};
  }
  if (!prev_row_numbers_for_thread_[utid].has_value()) {
    prev_row_numbers_for_thread_[utid] = RelatedRows{base::nullopt, row_num};
  }
  prev_row_numbers_for_thread_[utid]->last_row = row_num;

  if (IsRunning(state)) {
    prev_row_numbers_for_thread_[utid]->last_blocked_row = base::nullopt;
  } else if (IsBlocked(state)) {
    prev_row_numbers_for_thread_[utid]->last_blocked_row = row_num;
  }
}

void ThreadStateTracker::ClosePendingState(int64_t end_ts,
                                           UniqueTid utid,
                                           bool data_loss) {
  // Discard close if there is no open state to close.
  if (!UtidInPrevRowNumbers(utid))
    return;

  auto row_ref = RowNumToRef(prev_row_numbers_for_thread_[utid]->last_row);

  // Update the duration only for states without data loss.
  if (!data_loss) {
    row_ref.set_dur(end_ts - row_ref.ts());
  }
}

bool ThreadStateTracker::IsRunning(StringId state) {
  return state == running_string_id_;
}

bool ThreadStateTracker::IsRunnable(StringId state) {
  return state == runnable_string_id_;
}

bool ThreadStateTracker::IsBlocked(StringId state) {
  return !(IsRunnable(state) || IsRunning(state));
}

}  // namespace trace_processor
}  // namespace perfetto
