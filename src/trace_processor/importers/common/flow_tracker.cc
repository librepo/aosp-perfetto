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

#include <limits>

#include <stdint.h>

#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

FlowTracker::FlowTracker(TraceProcessorContext* context) : context_(context) {}

FlowTracker::~FlowTracker() = default;

void FlowTracker::Start(FlowId flow_id, SliceId open_slice_id) {
  if (flow_to_slice_map_.count(flow_id) == 0) {
    flow_to_slice_map_[flow_id] = open_slice_id;
  } else {
    context_->storage->IncrementStats(stats::flow_duplicate_id);
  }
}

void FlowTracker::Step(FlowId flow_id, SliceId open_slice_id) {
  if (flow_to_slice_map_.count(flow_id) != 0) {
    SliceId slice_out_id = flow_to_slice_map_[flow_id];
    InsertFlow(slice_out_id, open_slice_id);
    flow_to_slice_map_[flow_id] = open_slice_id;
  } else {
    context_->storage->IncrementStats(stats::flow_step_without_start);
  }
}

void FlowTracker::End(FlowId flow_id,
                      base::Optional<SliceId> open_slice_id,
                      bool bind_enclosing_slice) {
  if (bind_enclosing_slice) {
    if (flow_to_slice_map_.count(flow_id) != 0) {
      SliceId slice_out_id = flow_to_slice_map_[flow_id];
      if (open_slice_id) {
        InsertFlow(slice_out_id, open_slice_id.value());
        flow_to_slice_map_.erase(flow_id);
      } else {
        context_->storage->IncrementStats(stats::flow_no_enclosing_slice);
      }
    } else {
      context_->storage->IncrementStats(stats::flow_step_without_start);
    }
  } else {
    pending_flow_ids_.push_back(flow_id);
  }
}

bool FlowTracker::HasPendingFlows() {
  return pending_flow_ids_.size() != 0;
}

void FlowTracker::CompletePendingFlows(SliceId open_slice_id) {
  for (auto it = pending_flow_ids_.begin(); it != pending_flow_ids_.end();
       ++it) {
    auto flow_id = *it;
    SliceId slice_out_id = flow_to_slice_map_[flow_id];
    InsertFlow(slice_out_id, open_slice_id);
  }
  pending_flow_ids_.clear();
}

void FlowTracker::InsertFlow(SliceId slice_out_id, SliceId slice_in_id) {
  tables::FlowTable::Row row(slice_out_id, slice_in_id);
  context_->storage->mutable_flow_table()->Insert(row);
}

}  // namespace trace_processor
}  // namespace perfetto
