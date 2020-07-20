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

#include <limits>

#include <stdint.h>

#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

FlowTracker::FlowTracker(TraceProcessorContext* context) : context_(context) {}

FlowTracker::~FlowTracker() = default;

void FlowTracker::Begin(TrackId track_id, FlowId flow_id) {
  base::Optional<SliceId> open_slice_id = open_slice_id_map_[track_id];
  if (!open_slice_id) {
    context_->storage->IncrementStats(stats::flow_no_enclosing_slice);
  } else if (flow_to_slice_map_.count(flow_id) != 0) {
    context_->storage->IncrementStats(stats::flow_duplicate_id);
  } else {
    flow_to_slice_map_[flow_id] = open_slice_id.value();
  }
}

void FlowTracker::Step(TrackId track_id, FlowId flow_id) {
  base::Optional<SliceId> open_slice_id = open_slice_id_map_[track_id];
  if (!open_slice_id) {
    context_->storage->IncrementStats(stats::flow_no_enclosing_slice);
  } else if (flow_to_slice_map_.count(flow_id) == 0) {
    context_->storage->IncrementStats(stats::flow_step_without_start);
  } else {
    SliceId slice_out_id = flow_to_slice_map_[flow_id];
    InsertFlow(slice_out_id, open_slice_id.value());
    flow_to_slice_map_[flow_id] = open_slice_id.value();
  }
}

void FlowTracker::End(TrackId track_id,
                      FlowId flow_id,
                      bool bind_enclosing_slice) {
  if (bind_enclosing_slice) {
    base::Optional<SliceId> open_slice_id = open_slice_id_map_[track_id];
    if (!open_slice_id) {
      context_->storage->IncrementStats(stats::flow_no_enclosing_slice);
    } else if (flow_to_slice_map_.count(flow_id) == 0) {
      // todo: flow_end_without_start
      context_->storage->IncrementStats(stats::flow_step_without_start);
    } else {
      SliceId slice_out_id = flow_to_slice_map_[flow_id];
      InsertFlow(slice_out_id, open_slice_id.value());
      flow_to_slice_map_.erase(flow_id);
    }
  } else {
    pending_flow_ids_map_[track_id].push_back(flow_id);
  }
}

FlowId FlowTracker::GetFlowId(StringId id, StringId cat, StringId name) {
  CombinedId combined_id = {id, cat, name};
  if (combined_to_flow_id_map_.find(combined_id) ==
      combined_to_flow_id_map_.end()) {
    combined_to_flow_id_map_[combined_id] =
        static_cast<FlowId>(combined_to_flow_id_map_.size());
  }
  return combined_to_flow_id_map_[combined_id];
}

void FlowTracker::SetMostRecentOpenSliceOnTrack(
    TrackId track_id,
    base::Optional<SliceId> slice_id) {
  open_slice_id_map_[track_id] = slice_id;
}

void FlowTracker::OnSliceBegin(TrackId track_id, SliceId slice_id) {
  auto pending_flow_ids = pending_flow_ids_map_[track_id];

  for (FlowId flow_id : pending_flow_ids) {
    SliceId slice_out_id = flow_to_slice_map_[flow_id];
    InsertFlow(slice_out_id, slice_id);
  }

  pending_flow_ids.clear();
}

void FlowTracker::OnSliceEnd(__attribute__((unused)) TrackId track_id,
                             __attribute__((unused)) SliceId slice_id) {
  // nothing for now
}

void FlowTracker::InsertFlow(SliceId slice_out_id, SliceId slice_in_id) {
  tables::FlowTable::Row row(slice_out_id, slice_in_id);
  context_->storage->mutable_flow_table()->Insert(row);
}

}  // namespace trace_processor
}  // namespace perfetto
