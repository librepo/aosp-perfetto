#include "src/trace_processor/importers/ftrace/thread_state_tracker.h"

#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {
ThreadStateTracker::ThreadStateTracker(TraceProcessorContext* context)
    : context_(context),
      running_string_id_(context->storage->InternString("Running")),
      runnable_string_id_(context->storage->InternString("R")),
      sched_blocked_reason_id_(
          context->storage->InternString("sched_blocked_reason")) {}
ThreadStateTracker::~ThreadStateTracker() = default;

void ThreadStateTracker::PushSchedSwitchEvent(int64_t event_ts,
                                              uint32_t cpu,
                                              UniqueTid prev_utid,
                                              StringId prev_state,
                                              UniqueTid next_utid) {
  // Code for states of previous thread running on the CPU. The last running
  // state will be updated with duration and we add new event with `prev_state`
  // as state. If it is not runnable we update the vector of sleeping events
  // with it, else add a nullopt. If it is running we should treat it as data
  // loss.
  bool data_loss_cond =
      utidInRows(prev_utid) &&
      !isRunning(RowNumToRef(rows_[prev_utid]->last_row).state());
  if (data_loss_cond) {
    ClosePendingState(event_ts, prev_utid, true);
  } else {
    ClosePendingState(event_ts, prev_utid);
  }
  AddOpenState(event_ts, prev_utid, prev_state);

  // Open a state with new thread on a cpu. If it was already running before we
  // need to treat it as data loss and close the previous state of the thread
  // with duration -1.
  data_loss_cond = utidInRows(next_utid) &&
                   isRunning(RowNumToRef(rows_[next_utid]->last_row).state());
  if (data_loss_cond) {
    ClosePendingState(event_ts, next_utid, true);
  } else {
    ClosePendingState(event_ts, next_utid);
  }
  AddOpenState(event_ts, next_utid, running_string_id_, cpu);
}

void ThreadStateTracker::PushWakingEvent(int64_t event_ts,
                                         UniqueTid utid,
                                         UniqueTid waker_utid) {
  // Only open new runnable state if thread does not have a state yet
  if (!utidInRows(utid)) {
    return;
  }
  auto last_row_ref = RowNumToRef(rows_[utid]->last_row);

  // You can only wake a blocked thread.
  if (!isBlocked(last_row_ref.state())) {
    return;
  }

  // Close the sleeping state and open runnable state
  ClosePendingState(event_ts, utid);
  AddOpenState(event_ts, utid, runnable_string_id_, base::nullopt, waker_utid);
}

void ThreadStateTracker::PushBlockingReason(
    UniqueTid utid,
    base::Optional<bool> io_wait,
    base::Optional<StringId> blocked_function) {
  // Return if there is no state, as there is no blocked reason available.
  if (!utidInRows(utid))
    return;

  // Return if no state is currently blocked.
  auto row_number = rows_[utid]->blocked_row;
  if (!row_number.has_value())
    return;

  auto row_reference = RowNumToRef(rows_[utid]->blocked_row.value());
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

  // Update rows_ vector
  if (rows_.size() <= utid) {
    rows_.resize(utid + 1);
    rows_[utid] = RelatedRows{base::nullopt, row_num};
  }
  if (!rows_[utid].has_value()) {
    rows_[utid] = RelatedRows{base::nullopt, row_num};
  }
  rows_[utid]->last_row = row_num;

  if (isRunning(state)) {
    rows_[utid]->blocked_row = base::nullopt;
  } else if (isBlocked(state)) {
    rows_[utid]->blocked_row = row_num;
  }
}

void ThreadStateTracker::ClosePendingState(int64_t end_ts,
                                           UniqueTid utid,
                                           bool data_loss) {
  // Discard close if there is no open state to close
  if (!utidInRows(utid))
    return;

  auto row_ref = RowNumToRef(rows_[utid]->last_row);

  // For data losses we set the duration to -1
  if (data_loss) {
    row_ref.set_dur(-1);
  } else {
    row_ref.set_dur(end_ts - row_ref.ts());
  }
}

bool ThreadStateTracker::isRunning(StringId state) {
  return state == running_string_id_;
}

bool ThreadStateTracker::isRunnable(StringId state) {
  return state == runnable_string_id_;
}

bool ThreadStateTracker::isBlocked(StringId state) {
  return !(isRunnable(state) || isRunning(state));
}

}  // namespace trace_processor
}  // namespace perfetto
