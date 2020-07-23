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

#include <vector>

#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace trace_processor {
namespace {

using ::testing::Eq;

TEST(FlowTrackerTest, SingleFlowEventExplicitInSliceBinding) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow_id = 1;
  SliceId out_slice_id(1);
  SliceId in_slice_id(2);
  TrackId track_1(1);
  TrackId track_2(2);

  tracker.OnSliceBegin(track_1, out_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, out_slice_id);
  tracker.Begin(track_1, flow_id);
  tracker.OnSliceEnd(track_1, out_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, base::nullopt);

  tracker.OnSliceBegin(track_2, in_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_2, in_slice_id);
  tracker.End(track_2, flow_id, true);
  tracker.OnSliceEnd(track_2, in_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_2, base::nullopt);

  const auto& flows = context.storage->flow_table();
  EXPECT_EQ(flows.row_count(), 1u);
  EXPECT_EQ(flows.slice_out()[0], out_slice_id);
  EXPECT_EQ(flows.slice_in()[0], in_slice_id);
}

TEST(FlowTrackerTest, SingleFlowEventWaitForNextSlice) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow_id = 1;
  SliceId out_slice_id(1);
  SliceId in_slice_id(2);
  TrackId track_1(1);
  TrackId track_2(2);

  tracker.OnSliceBegin(track_1, out_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, out_slice_id);
  tracker.Begin(track_1, flow_id);
  tracker.OnSliceEnd(track_1, out_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, base::nullopt);

  tracker.End(track_2, flow_id, false);

  const auto& flows = context.storage->flow_table();

  EXPECT_EQ(flows.row_count(), 0u);

  tracker.OnSliceBegin(track_2, in_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_2, in_slice_id);
  tracker.OnSliceEnd(track_2, in_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_2, base::nullopt);

  EXPECT_EQ(flows.row_count(), 1u);
  EXPECT_EQ(flows.slice_out()[0], out_slice_id);
  EXPECT_EQ(flows.slice_in()[0], in_slice_id);
}

TEST(FlowTrackerTest, TwoFlowEventsWaitForNextSlice) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow1_id = 1;
  FlowId flow2_id = 2;
  SliceId out_slice1_id(1);
  SliceId out_slice2_id(2);
  SliceId in_slice_id(3);
  TrackId track_1(1);
  TrackId track_2(2);

  // begin flow1 in enclosing slice1
  tracker.OnSliceBegin(track_1, out_slice1_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, out_slice1_id);
  tracker.Begin(track_1, flow1_id);
  tracker.End(track_2, flow1_id, false);
  tracker.OnSliceEnd(track_1, out_slice1_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, base::nullopt);

  // begin flow2 in enclosing slice2
  tracker.OnSliceBegin(track_1, out_slice2_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, out_slice2_id);
  tracker.Begin(track_1, flow2_id);
  tracker.End(track_2, flow2_id, false);
  tracker.OnSliceEnd(track_1, out_slice2_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, base::nullopt);

  const auto& flows = context.storage->flow_table();

  EXPECT_EQ(flows.row_count(), 0u);

  // close all pending flows
  tracker.OnSliceBegin(track_2, in_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, in_slice_id);
  tracker.OnSliceEnd(track_2, in_slice_id);
  tracker.UpdateMostRecentOpenSliceOnTrack(track_1, base::nullopt);

  EXPECT_EQ(flows.row_count(), 2u);
  EXPECT_EQ(flows.slice_out()[0], out_slice1_id);
  EXPECT_EQ(flows.slice_in()[0], in_slice_id);
  EXPECT_EQ(flows.slice_out()[1], out_slice2_id);
  EXPECT_EQ(flows.slice_in()[1], in_slice_id);
}

// TODO: more tests

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
