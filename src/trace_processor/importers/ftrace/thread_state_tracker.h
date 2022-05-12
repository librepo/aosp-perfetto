#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_THREAD_STATE_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_THREAD_STATE_TRACKER_H_

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

// Responsible for filling the Thread State table by analysing sched switches,
// waking events and blocking reasons.
class ThreadStateTracker : public Destructible {
 public:
  explicit ThreadStateTracker(TraceProcessorContext*);
  ThreadStateTracker(const ThreadStateTracker&) = delete;
  ThreadStateTracker& operator=(const ThreadStateTracker&) = delete;
  ~ThreadStateTracker() override;
  static ThreadStateTracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->thread_state_tracker) {
      context->thread_state_tracker.reset(new ThreadStateTracker(context));
    }
    return static_cast<ThreadStateTracker*>(
        context->thread_state_tracker.get());
  }

  // Puts a new thread on the CPU: updates the duration and end time of the
  // previous thread state, starts a new state for it and starts new `running`
  // thread on this CPU.
  void PushSchedSwitchEvent(int64_t event_ts,
                            uint32_t cpu,
                            UniqueTid prev_utid,
                            StringId prev_state,
                            UniqueTid next_utid);

  // Changes the state of the sleeping UTID to runnable: updates the previous
  // sleeping state with end time and duration and creates a new `runnable`
  // state. Will put pending sleep event on the thread to the table and update
  // pending thread states.
  void PushWakingEvent(int64_t event_ts, UniqueTid utid, UniqueTid waker_utid);

  // Updates the blocking reason (is `io_wait` and `blocked_function`) of the
  // sleeping state for the UTID. If the UTID is currently not sleeping we
  // discard the blocking reason, as it was most likely caused by race
  // condition. Modifies last reasonable sleeping state.
  void PushBlockingReason(UniqueTid utid,
                          base::Optional<bool> io_wait,
                          base::Optional<StringId> blocked_function);

  // Puts all pending slices to the ThreadState table.
  void FlushPendingStates();

 private:
  // Information about the thread state not yet put into the ThreadState table.
  enum ThreadInfoStates { Sleeping, Runnable, Running };

  // Optionality to remove boiler plate code.
  struct ThreadStateInfo {
    base::Optional<int64_t> ts;
    base::Optional<int64_t> dur;
    base::Optional<uint32_t> cpu;
    base::Optional<StringId> state;

    // Blocked reasons, only for sleeping states.
    base::Optional<bool> io_wait;
    base::Optional<StringId> blocked_function;

    // Helper atribute
    base::Optional<ThreadInfoStates> thread_state;
  };

  void AddOpenState(int64_t ts,
                    UniqueTid utid,
                    StringId state,
                    base::Optional<uint32_t> cpu = base::nullopt,
                    base::Optional<UniqueTid> waker_utid = base::nullopt);
  void ClosePendingState(int64_t end_ts,
                         UniqueTid utid,
                         bool data_loss = false);

  bool isRunning(StringId state);
  bool isBlocked(StringId state);
  bool isRunnable(StringId state);

  bool utidInRows(UniqueTid utid) {
    return utid < rows_.size() && rows_[utid].has_value();
  }

  tables::ThreadStateTable::RowReference RowNumToRef(
      tables::ThreadStateTable::RowNumber row_number) {
    return row_number.ToRowReference(
        context_->storage->mutable_thread_state_table());
  }

  TraceProcessorContext* const context_;

  // Strings
  StringId running_string_id_;
  StringId runnable_string_id_;
  StringId sched_blocked_reason_id_;

  // Blocked reason will affect the last sleeping row if the last row is not
  // running, so we need to cache it.

  struct RelatedRows {
    base::Optional<tables::ThreadStateTable::RowNumber> blocked_row;
    tables::ThreadStateTable::RowNumber last_row;
  };

  std::vector<base::Optional<RelatedRows>> rows_;
};
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_THREAD_STATE_TRACKER_H_
