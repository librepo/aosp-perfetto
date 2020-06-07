/*
 * Copyright (C) 2018 The Android Open Source Project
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

  FlowId flow_id = 1u;
  SliceId out_slice_id(1);
  SliceId in_slice_id(2);

  tracker.Start(flow_id, out_slice_id);
  tracker.End(flow_id, in_slice_id, true);

  const auto& flows = context.storage->flow_table();
  EXPECT_EQ(flows.row_count(), 1u);
  EXPECT_EQ(flows.slice_out()[0], out_slice_id);
  EXPECT_EQ(flows.slice_in()[0], in_slice_id);
}

TEST(FlowTrackerTest, SingleFlowEventWaitForNextSlice) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow_id = 1u;
  SliceId out_slice_id(1);
  SliceId in_slice_id(2);

  tracker.Start(flow_id, out_slice_id);
  tracker.End(flow_id, base::nullopt, false);

  const auto& flows = context.storage->flow_table();

  EXPECT_EQ(flows.row_count(), 0u);
  EXPECT_EQ(tracker.HasPendingFlows(), true);

  tracker.CompletePendingFlows(in_slice_id);

  EXPECT_EQ(flows.row_count(), 1u);
  EXPECT_EQ(flows.slice_out()[0], out_slice_id);
  EXPECT_EQ(flows.slice_in()[0], in_slice_id);
}

TEST(FlowTrackerTest, TwoFlowEventsWaitForNextSlice) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow1_id = 1u;
  FlowId flow2_id = 2u;
  SliceId out_slice1_id(1);
  SliceId out_slice2_id(2);
  SliceId in_slice_id(3);

  tracker.Start(flow1_id, out_slice1_id);
  tracker.End(flow1_id, base::nullopt, false);

  tracker.Start(flow2_id, out_slice2_id);
  tracker.End(flow2_id, base::nullopt, false);

  const auto& flows = context.storage->flow_table();

  EXPECT_EQ(flows.row_count(), 0u);
  EXPECT_EQ(tracker.HasPendingFlows(), true);

  tracker.CompletePendingFlows(in_slice_id);

  EXPECT_EQ(flows.row_count(), 2u);
  EXPECT_EQ(flows.slice_out()[0], out_slice1_id);
  EXPECT_EQ(flows.slice_in()[0], in_slice_id);
  EXPECT_EQ(flows.slice_out()[1], out_slice2_id);
  EXPECT_EQ(flows.slice_in()[1], in_slice_id);
}

TEST(FlowTrackerTest, TwoFlowEventsInterleavedWaitForNextSlice) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow1_id = 1u;
  FlowId flow2_id = 2u;
  SliceId out_slice1_id(1);
  SliceId out_slice2_id(2);
  SliceId in_slice_id(3);

  tracker.Start(flow1_id, out_slice1_id);
  tracker.Start(flow2_id, out_slice2_id);
  tracker.End(flow1_id, base::nullopt, false);
  tracker.End(flow2_id, base::nullopt, false);

  const auto& flows = context.storage->flow_table();

  EXPECT_EQ(flows.row_count(), 0u);
  EXPECT_EQ(tracker.HasPendingFlows(), true);

  tracker.CompletePendingFlows(in_slice_id);

  EXPECT_EQ(flows.row_count(), 2u);
  EXPECT_EQ(flows.slice_out()[0], out_slice1_id);
  EXPECT_EQ(flows.slice_in()[0], in_slice_id);
  EXPECT_EQ(flows.slice_out()[1], out_slice2_id);
  EXPECT_EQ(flows.slice_in()[1], in_slice_id);
}

TEST(FlowTrackerTest, SteppedFlowEvent) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow_id = 1u;
  SliceId out_slice_id(1);
  SliceId step_slice_id(2);
  SliceId in_slice_id(3);

  tracker.Start(flow_id, out_slice_id);
  tracker.Step(flow_id, step_slice_id);
  tracker.End(flow_id, in_slice_id, true);

  const auto& flows = context.storage->flow_table();

  EXPECT_EQ(flows.row_count(), 2u);
  EXPECT_EQ(flows.slice_out()[0], out_slice_id);
  EXPECT_EQ(flows.slice_in()[0], step_slice_id);
  EXPECT_EQ(flows.slice_out()[1], step_slice_id);
  EXPECT_EQ(flows.slice_in()[1], in_slice_id);
}

TEST(FlowTrackerTest, TwoSteppedFlowEvent) {
  TraceProcessorContext context;
  context.storage.reset(new TraceStorage());
  FlowTracker tracker(&context);

  FlowId flow_id = 1u;
  SliceId out_slice_id(1);
  SliceId step1_slice_id(2);
  SliceId step2_slice_id(2);
  SliceId in_slice_id(4);

  tracker.Start(flow_id, out_slice_id);
  tracker.Step(flow_id, step1_slice_id);
  tracker.Step(flow_id, step2_slice_id);
  tracker.End(flow_id, in_slice_id, true);

  const auto& flows = context.storage->flow_table();

  EXPECT_EQ(flows.row_count(), 3u);
  EXPECT_EQ(flows.slice_out()[0], out_slice_id);
  EXPECT_EQ(flows.slice_in()[0], step1_slice_id);
  EXPECT_EQ(flows.slice_out()[1], step1_slice_id);
  EXPECT_EQ(flows.slice_in()[1], step2_slice_id);
  EXPECT_EQ(flows.slice_out()[2], step2_slice_id);
  EXPECT_EQ(flows.slice_in()[2], in_slice_id);
}

}  // namespace
}  // namespace trace_processor
}  // namespace perfetto
