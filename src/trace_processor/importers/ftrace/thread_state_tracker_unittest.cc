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

#include "src/trace_processor/importers/ftrace/thread_state_tracker.h"

#include <algorithm>

#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/global_args_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

constexpr int CPU = 0;
constexpr int IDLE_THREAD = 0;
constexpr int THREAD_A = 1;
constexpr int THREAD_B = 2;
constexpr int THREAD_C = 3;
static constexpr char kRunning[] = "Running";
static constexpr char kRunnable[] = "R";
static constexpr char kBlockedFunction[] = "blocked1";

class ThreadStateTrackerUnittest : public testing::Test {
 public:
  ThreadStateTrackerUnittest() {
    context.storage.reset(new TraceStorage());
    context.global_args_tracker.reset(new GlobalArgsTracker(&context));
    context.args_tracker.reset(new ArgsTracker(&context));
    thread_state_tracker_.reset(new ThreadStateTracker(&context));
  }

  StringId StringIdOf(const char* s) {
    return context.storage->InternString(s);
  }

  tables::ThreadStateTable::ConstIterator getRowsIt() {
    return context.storage->thread_state_table().FilterToIterator({});
  }

  void VerifyThreadState(const tables::ThreadStateTable::ConstIterator& it,
                         int64_t from,
                         base::Optional<int64_t> to,
                         UniqueTid utid,
                         const char* state,
                         base::Optional<bool> io_wait = base::nullopt,
                         base::Optional<StringId> = base::nullopt) {
    ASSERT_EQ(it.ts(), from);
    ASSERT_EQ(it.dur(), to ? *to - from : -1);
    ASSERT_EQ(it.utid(), utid);
    if (state == kRunning) {
      // ASSERT_EQ(it.cpu(), 0u);
    } else {
      // ASSERT_EQ(it.cpu(), base::nullopt);
    }
    ASSERT_STREQ(context.storage->GetString(it.state()).c_str(), state);
    PERFETTO_ELOG(
        "ANNAOZ: for UTID = %u --- io_wait = %u vs. it.io_wait() = %u", utid,
        io_wait.value_or(1000000), it.io_wait().value_or(1000000));
    PERFETTO_ELOG("%u %u", it.io_wait().has_value(), io_wait.has_value());
    ASSERT_EQ(it.io_wait(), io_wait);

    // ASSERT_EQ(it.blocked_function(), blocked_function);
  }

  StringId running_string_id;
  StringId runnable_string_id;
  StringId sched_blocked_reason_id;

 protected:
  std::unique_ptr<ThreadStateTracker> thread_state_tracker_;
  TraceProcessorContext context;
};

TEST_F(ThreadStateTrackerUnittest, BasicWakingEvent) {
  thread_state_tracker_->PushWakingEvent(10, THREAD_A, THREAD_C);

  ASSERT_EQ(context.storage->thread_state_table().row_count(), 1ul);
  auto row_it = getRowsIt();
  VerifyThreadState(row_it, 10, base::nullopt, THREAD_A, kRunnable);
}

TEST_F(ThreadStateTrackerUnittest, BasicPushSchedSwitchEvent) {
  thread_state_tracker_->PushSchedSwitchEvent(10, CPU, THREAD_A,
                                              StringIdOf("S"), THREAD_B);

  ASSERT_EQ(context.storage->thread_state_table().row_count(), 2ul);
  auto rows_it = getRowsIt();
  VerifyThreadState(rows_it, 10, base::nullopt, THREAD_A, "S");
  ++rows_it;
  VerifyThreadState(rows_it, 10, base::nullopt, THREAD_B, kRunning);
}

TEST_F(ThreadStateTrackerUnittest, BasicPushBlockedReason) {
  thread_state_tracker_->PushSchedSwitchEvent(10, CPU, THREAD_A,
                                              StringIdOf("S"), THREAD_B);
  thread_state_tracker_->PushBlockingReason(THREAD_A, true,
                                            StringIdOf(kBlockedFunction));

  auto rows_it = getRowsIt();
  VerifyThreadState(rows_it, 10, base::nullopt, THREAD_A, "S", true,
                    StringIdOf(kBlockedFunction));
}

TEST_F(ThreadStateTrackerUnittest, CloseState) {
  // Add a new runnable state of THREAD_A at ts=10.
  thread_state_tracker_->PushSchedSwitchEvent(10, CPU, THREAD_A,
                                              StringIdOf(kRunnable), THREAD_B);

  // Close the runnable state of THREAD_A at ts=20 and make it run on the CPU.
  thread_state_tracker_->PushSchedSwitchEvent(20, CPU, THREAD_B,
                                              StringIdOf("S"), THREAD_A);

  auto rows_it = getRowsIt();
  VerifyThreadState(rows_it, 10, 20, THREAD_A, kRunnable);
  ++rows_it;
  VerifyThreadState(rows_it, 10, 20, THREAD_B, kRunning);
}

TEST_F(ThreadStateTrackerUnittest, PushIdleThread) {
  thread_state_tracker_->PushSchedSwitchEvent(10, CPU, IDLE_THREAD,
                                              StringIdOf(kRunnable), THREAD_A);
  auto rows_it = getRowsIt();

  // The opening of idle_thred should be discarded so the first row will be for
  // the THREAD_A.
  VerifyThreadState(rows_it, 10, base::nullopt, THREAD_A, kRunning);
}

TEST_F(ThreadStateTrackerUnittest, SchedBlockedReasonWithIdle) {
  thread_state_tracker_->PushSchedSwitchEvent(1, CPU, 0, StringIdOf("D"), 269);
  thread_state_tracker_->PushSchedSwitchEvent(2, CPU, 269, StringIdOf("D"), 0);
  thread_state_tracker_->PushBlockingReason(269, 0, base::nullopt);
  thread_state_tracker_->PushSchedSwitchEvent(3, CPU, 0, StringIdOf("D"), 2172);
  thread_state_tracker_->PushSchedSwitchEvent(4, CPU, 2172, StringIdOf("D"), 0);
  thread_state_tracker_->PushBlockingReason(2172, 1, base::nullopt);

  auto rows_it = getRowsIt();

  VerifyThreadState(rows_it, 1, 2, 269, kRunning);
  ++rows_it;
  VerifyThreadState(rows_it, 2, base::nullopt, 269, "D", 0);
  ++rows_it;
  VerifyThreadState(rows_it, 3, 4, 2172, kRunning);
  ++rows_it;
  VerifyThreadState(rows_it, 4, base::nullopt, 2172, "D", 0);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
