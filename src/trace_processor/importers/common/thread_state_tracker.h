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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_THREAD_STATE_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_THREAD_STATE_TRACKER_H_

#include <optional>

#include "perfetto/ext/base/flat_hash_map.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/sched_tables_py.h"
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

  // Will cause addition of state and update of the previous state for next_utid
  // and prev_utid.
  void PushSchedSwitchEvent(int64_t event_ts,
                            uint32_t cpu,
                            UniqueTid prev_utid,
                            StringId prev_state,
                            UniqueTid next_utid);

  // Will add a runnable state for utid and close the previously blocked one.
  void PushWakingEvent(int64_t event_ts,
                       UniqueTid utid,
                       UniqueTid waker_utid,
                       std::optional<uint16_t> common_flags = std::nullopt);

  // Will add a runnable state for utid. For a new task there are no previous
  // states to close.
  void PushNewTaskEvent(int64_t event_ts, UniqueTid utid, UniqueTid waker_utid);

  // Updates the current blocked state for utid with blocked reason.
  void PushBlockedReason(UniqueTid utid,
                         bool io_wait,
                         std::optional<StringId> blocked_function);

 private:
  void AddOpenState(int64_t ts,
                    UniqueTid utid,
                    StringId state,
                    std::optional<uint16_t> cpu = std::nullopt,
                    std::optional<UniqueTid> waker_utid = std::nullopt,
                    std::optional<uint16_t> common_flags = std::nullopt);
  void ClosePendingState(int64_t end_ts, UniqueTid utid);

  uint32_t CommonFlagsToIrqContext(uint32_t common_flags);

  bool IsRunning(StringId state);
  bool IsBlocked(StringId state);
  bool IsRunnable(StringId state);

  bool HasPendingThreadState(UniqueTid utid) {
    return utid < pending_states_.size() && pending_states_[utid].has_value();
  }

  tables::ThreadStateTable::RowReference RowNumToRef(
      tables::ThreadStateTable::RowNumber row_number) {
    return row_number.ToRowReference(storage_->mutable_thread_state_table());
  }

  std::optional<tables::ThreadStateTable::Id> PendingRowId(UniqueTid utid) {
    if (!HasPendingThreadState(utid))
      return std::nullopt;
    return RowNumToRef(pending_states_[utid]->pending_row).id();
  }

  TraceStorage* const storage_;
  TraceProcessorContext* const context_;

  StringId running_string_id_;
  StringId runnable_string_id_;
  StringId runnable_preempted_string_id_;

  struct RelatedRows {
    std::optional<tables::ThreadStateTable::RowNumber> last_blocked_row;
    tables::ThreadStateTable::RowNumber pending_row;
  };
  std::vector<std::optional<RelatedRows>> pending_states_;

  // Note: the wakeup still waits for descheduling of the target (see
  // |try_to_wake_up|), so we retain the property that waker is running at the
  // time of the wakeup, even when deferring the apparent wakeup.
  struct UnresolvedWakeup {
    // filled in by the initiating sched_waking:
    std::optional<UniqueTid> waker_utid;
    std::optional<tables::ThreadStateTable::Id> waker_id;
    std::optional<bool> waker_irq_context;
    // filled in by the next switch-out:
    std::optional<StringId> next_switch_out_state;
    // filled in by sched_blocked_reason:
    std::optional<bool> io_wait;
    std::optional<StringId> blocked_function;
  };
  base::FlatHashMap<UniqueTid, UnresolvedWakeup> unresolved_wakeups_;

  // Table ref:
  // C('ts', CppInt64(), flags=ColumnFlag.SORTED),
  // C('dur', CppInt64()),
  // C('cpu', CppOptional(CppUint32())),
  // C('utid', CppUint32()),
  // C('state', CppString()),
  // C('io_wait', CppOptional(CppUint32())),
  // C('blocked_function', CppOptional(CppString())),
  // C('waker_utid', CppOptional(CppUint32())),
  // C('waker_id', CppOptional(CppSelfTableId())),
  // C('irq_context', CppOptional(CppUint32())),
};
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_THREAD_STATE_TRACKER_H_
