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

#include "src/trace_processor/syscall_tracker.h"

#include "src/trace_processor/slice_tracker.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

using ::testing::_;
using ::testing::Return;
using ::testing::SaveArg;

class MockTrackTracker : public TrackTracker {
 public:
  MockTrackTracker(TraceProcessorContext* context) : TrackTracker(context) {}
  virtual ~MockTrackTracker() = default;

  MOCK_METHOD1(InternThreadTrack,
               TrackId(const tables::ThreadTrackTable::Row& row));
};

class MockSliceTracker : public SliceTracker {
 public:
  MockSliceTracker(TraceProcessorContext* context) : SliceTracker(context) {}
  virtual ~MockSliceTracker() = default;

  MOCK_METHOD5(Begin,
               base::Optional<uint32_t>(int64_t timestamp,
                                        TrackId track_id,
                                        StringId cat,
                                        StringId name,
                                        SetArgsCallback args_callback));
  MOCK_METHOD5(End,
               base::Optional<uint32_t>(int64_t timestamp,
                                        TrackId track_id,
                                        StringId cat,
                                        StringId name,
                                        SetArgsCallback args_callback));
};

class SyscallTrackerTest : public ::testing::Test {
 public:
  SyscallTrackerTest() {
    context.storage.reset(new TraceStorage());
    track_tracker = new MockTrackTracker(&context);
    slice_tracker = new MockSliceTracker(&context);
    context.track_tracker.reset(track_tracker);
    context.slice_tracker.reset(slice_tracker);
    context.syscall_tracker.reset(new SyscallTracker(&context));
  }

 protected:
  TraceProcessorContext context;
  MockTrackTracker* track_tracker;
  MockSliceTracker* slice_tracker;
};

TEST_F(SyscallTrackerTest, ReportUnknownSyscalls) {
  StringId begin_name = 0;
  StringId end_name = 0;
  EXPECT_CALL(*track_tracker, InternThreadTrack(tables::ThreadTrackTable::Row(
                                  kNullStringId, 42)))
      .WillRepeatedly(Return(35));
  EXPECT_CALL(*slice_tracker, Begin(100, 35, kNullStringId, _, _))
      .WillOnce(DoAll(SaveArg<3>(&begin_name), Return(base::nullopt)));
  EXPECT_CALL(*slice_tracker, End(110, 35, kNullStringId, _, _))
      .WillOnce(DoAll(SaveArg<3>(&end_name), Return(base::nullopt)));

  context.syscall_tracker->Enter(100 /*ts*/, 42 /*utid*/, 57 /*sys_read*/);
  context.syscall_tracker->Exit(110 /*ts*/, 42 /*utid*/, 57 /*sys_read*/);
  EXPECT_EQ(context.storage->GetString(begin_name), "sys_57");
  EXPECT_EQ(context.storage->GetString(end_name), "sys_57");
}

TEST_F(SyscallTrackerTest, IgnoreWriteSyscalls) {
  context.syscall_tracker->SetArchitecture(kAarch64);
  EXPECT_CALL(*slice_tracker, Begin(_, _, _, _, _)).Times(0);
  EXPECT_CALL(*slice_tracker, End(_, _, _, _, _)).Times(0);

  context.syscall_tracker->Enter(100 /*ts*/, 42 /*utid*/, 64 /*sys_write*/);
  context.syscall_tracker->Exit(110 /*ts*/, 42 /*utid*/, 64 /*sys_write*/);
}

TEST_F(SyscallTrackerTest, Aarch64) {
  StringId begin_name = 0;
  StringId end_name = 0;
  EXPECT_CALL(*track_tracker, InternThreadTrack(tables::ThreadTrackTable::Row(
                                  kNullStringId, 42)))
      .WillRepeatedly(Return(35));
  EXPECT_CALL(*slice_tracker, Begin(100, 35, kNullStringId, _, _))
      .WillOnce(DoAll(SaveArg<3>(&begin_name), Return(base::nullopt)));
  EXPECT_CALL(*slice_tracker, End(110, 35, kNullStringId, _, _))
      .WillOnce(DoAll(SaveArg<3>(&end_name), Return(base::nullopt)));

  context.syscall_tracker->SetArchitecture(kAarch64);
  context.syscall_tracker->Enter(100 /*ts*/, 42 /*utid*/, 63 /*sys_read*/);
  context.syscall_tracker->Exit(110 /*ts*/, 42 /*utid*/, 63 /*sys_read*/);
  EXPECT_EQ(context.storage->GetString(begin_name), "sys_read");
  EXPECT_EQ(context.storage->GetString(end_name), "sys_read");
}

TEST_F(SyscallTrackerTest, x8664) {
  StringId begin_name = 0;
  StringId end_name = 0;
  EXPECT_CALL(*track_tracker, InternThreadTrack(tables::ThreadTrackTable::Row(
                                  kNullStringId, 42)))
      .WillRepeatedly(Return(35));
  EXPECT_CALL(*slice_tracker, Begin(100, 35, kNullStringId, _, _))
      .WillOnce(DoAll(SaveArg<3>(&begin_name), Return(base::nullopt)));
  EXPECT_CALL(*slice_tracker, End(110, 35, kNullStringId, _, _))
      .WillOnce(DoAll(SaveArg<3>(&end_name), Return(base::nullopt)));

  context.syscall_tracker->SetArchitecture(kX86_64);
  context.syscall_tracker->Enter(100 /*ts*/, 42 /*utid*/, 0 /*sys_read*/);
  context.syscall_tracker->Exit(110 /*ts*/, 42 /*utid*/, 0 /*sys_read*/);
  EXPECT_EQ(context.storage->GetString(begin_name), "sys_read");
  EXPECT_EQ(context.storage->GetString(end_name), "sys_read");
}

TEST_F(SyscallTrackerTest, SyscallNumberTooLarge) {
  EXPECT_CALL(*slice_tracker, Begin(_, _, _, _, _)).Times(0);
  EXPECT_CALL(*slice_tracker, End(_, _, _, _, _)).Times(0);
  context.syscall_tracker->SetArchitecture(kAarch64);
  context.syscall_tracker->Enter(100 /*ts*/, 42 /*utid*/, 9999);
  context.syscall_tracker->Exit(110 /*ts*/, 42 /*utid*/, 9999);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
