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

#include "src/trace_processor/heap_profile_tracker.h"

#include "src/trace_processor/process_tracker.h"
#include "src/trace_processor/trace_processor_context.h"

#include "perfetto/base/logging.h"

#include <map>
#include <set>

namespace perfetto {
namespace trace_processor {

HeapProfileTracker::HeapProfileTracker(TraceProcessorContext* context)
    : context_(context), empty_(context_->storage->InternString({"", 0})) {}

HeapProfileTracker::~HeapProfileTracker() = default;

void HeapProfileTracker::SetProfilePacketIndex(uint32_t seq_id,
                                               uint64_t index) {
  SequenceState& sequence_state = sequence_state_[seq_id];
  if (sequence_state.last_profile_packet_index != 0 &&
      sequence_state.last_profile_packet_index + 1 != index) {
    context_->storage->IncrementStats(stats::heapprofd_missing_packet);
  }
  sequence_state.last_profile_packet_index = index;
}

void HeapProfileTracker::AddAllocation(
    uint32_t seq_id,
    tables::HeapProfileAllocationTable::Row alloc_row,
    tables::HeapProfileAllocationTable::Row free_row) {
  PERFETTO_CHECK(alloc_row.callsite_id == free_row.callsite_id);
  SequenceState& sequence_state = sequence_state_[seq_id];
  UniquePid upid = sequence_state.upid;

  tables::HeapProfileAllocationTable::Row alloc_delta = alloc_row;
  tables::HeapProfileAllocationTable::Row free_delta = free_row;

  auto prev_alloc_it =
      sequence_state.prev_alloc.find({upid, alloc_row.callsite_id});
  if (prev_alloc_it == sequence_state.prev_alloc.end()) {
    tables::HeapProfileAllocationTable::Row d{};
    d.ts = alloc_row.ts;
    d.upid = alloc_row.upid;
    d.callsite_id = alloc_row.callsite_id;
    std::tie(prev_alloc_it, std::ignore) = sequence_state.prev_alloc.emplace(
        std::make_pair(upid, alloc_row.callsite_id), std::move(d));
  }

  tables::HeapProfileAllocationTable::Row& prev_alloc = prev_alloc_it->second;
  alloc_delta.count -= prev_alloc.count;
  alloc_delta.size -= prev_alloc.size;
  alloc_delta.cumulative_count -= prev_alloc.cumulative_count;
  alloc_delta.cumulative_size -= prev_alloc.cumulative_size;

  auto prev_free_it =
      sequence_state.prev_free.find({upid, free_row.callsite_id});
  if (prev_free_it == sequence_state.prev_free.end()) {
    tables::HeapProfileAllocationTable::Row d{};
    d.ts = free_row.ts;
    d.upid = free_row.upid;
    d.callsite_id = free_row.callsite_id;
    std::tie(prev_free_it, std::ignore) = sequence_state.prev_free.emplace(
        std::make_pair(upid, free_row.callsite_id), std::move(d));
  }

  tables::HeapProfileAllocationTable::Row& prev_free = prev_free_it->second;
  free_delta.count -= prev_free.count;
  free_delta.size -= prev_free.size;
  free_delta.cumulative_count -= prev_free.cumulative_count;
  free_delta.cumulative_size -= prev_free.cumulative_size;

  context_->storage->mutable_heap_profile_allocation_table()->Insert(
      alloc_delta);
  context_->storage->mutable_heap_profile_allocation_table()->Insert(
      free_delta);

  prev_alloc = std::move(alloc_row);
  prev_free = std::move(free_row);
}

void HeapProfileTracker::StoreAllocation(uint32_t seq_id,
                                         SourceAllocation alloc) {
  SequenceState& sequence_state = sequence_state_[seq_id];

  UniquePid upid = context_->process_tracker->GetOrCreateProcess(
      static_cast<uint32_t>(alloc.pid));
  PERFETTO_CHECK(sequence_state.upid == 0 || sequence_state.upid == upid);
  sequence_state.upid = upid;

  sequence_state.pending_allocs.emplace_back(std::move(alloc));
}

void HeapProfileTracker::CommitAllocations(
    uint32_t seq_id,
    StackProfileTracker* stack_profile_tracker,
    const StackProfileTracker::InternLookup* intern_lookup) {
  SequenceState& sequence_state = sequence_state_[seq_id];

  std::set<int64_t> frontier;
  std::map<int64_t, tables::HeapProfileAllocationTable::Row> alloc_rows;
  std::map<int64_t, tables::HeapProfileAllocationTable::Row> free_rows;
  for (const auto& alloc : sequence_state.pending_allocs) {
    auto maybe_callstack_id =
        stack_profile_tracker->FindCallstack(alloc.callstack_id, intern_lookup);
    if (!maybe_callstack_id)
      continue;

    int64_t id = *maybe_callstack_id;
    frontier.emplace(id);
    alloc_rows[id].ts = alloc.timestamp;
    alloc_rows[id].upid = sequence_state.upid;
    alloc_rows[id].callsite_id = id;
    alloc_rows[id].count = static_cast<int64_t>(alloc.alloc_count);
    alloc_rows[id].size = static_cast<int64_t>(alloc.self_allocated);

    free_rows[id].ts = alloc.timestamp;
    free_rows[id].upid = sequence_state.upid;
    free_rows[id].callsite_id = id;
    free_rows[id].count = -static_cast<int64_t>(alloc.free_count);
    free_rows[id].size = -static_cast<int64_t>(alloc.self_freed);
  }

  std::set<int64_t> callstack_ids;
  while (!frontier.empty()) {
    callstack_ids.insert(frontier.begin(), frontier.end());
    std::set<int64_t> new_frontier;
    for (int64_t id : frontier) {
      base::Optional<int64_t> maybe_parent_id =
          stack_profile_tracker->FindParent(id);
      if (maybe_parent_id) {
        int64_t parent_id = *maybe_parent_id;
        if (callstack_ids.find(parent_id) == callstack_ids.end())
          new_frontier.emplace(parent_id);
      }
    }
    frontier = std::move(new_frontier);
  }

  for (auto it = callstack_ids.rbegin(); it != callstack_ids.rend(); ++it) {
    int64_t id = *it;
    alloc_rows[id].cumulative_size += alloc_rows[id].size;
    alloc_rows[id].cumulative_count += alloc_rows[id].count;
    free_rows[id].cumulative_size += free_rows[id].size;
    free_rows[id].cumulative_count += free_rows[id].count;

    base::Optional<int64_t> maybe_parent_id =
        stack_profile_tracker->FindParent(id);
    if (maybe_parent_id) {
      int64_t parent_id = *maybe_parent_id;
      PERFETTO_CHECK(parent_id < id);
      PERFETTO_LOG("%" PRId64 " -> %" PRId64 " (%" PRId64 " )", id, parent_id,
                   alloc_rows[id].size);

      PERFETTO_CHECK(alloc_rows[parent_id].size == 0);
      alloc_rows[parent_id].callsite_id = parent_id;
      alloc_rows[parent_id].ts = alloc_rows[id].ts;
      alloc_rows[parent_id].upid = sequence_state.upid;

      alloc_rows[parent_id].cumulative_size += alloc_rows[id].cumulative_size;
      alloc_rows[parent_id].cumulative_count += alloc_rows[id].cumulative_count;

      free_rows[parent_id].callsite_id = parent_id;
      free_rows[parent_id].ts = alloc_rows[id].ts;
      free_rows[parent_id].upid = sequence_state.upid;

      free_rows[parent_id].cumulative_size += free_rows[id].cumulative_size;
      free_rows[parent_id].cumulative_count += free_rows[id].cumulative_count;
    }
  }

  PERFETTO_CHECK(alloc_rows.size() == free_rows.size());

  auto alloc_it = alloc_rows.begin();
  auto free_it = free_rows.begin();

  for (; alloc_it != alloc_rows.end() && free_it != free_rows.end();
       ++alloc_it, ++free_it) {
    tables::HeapProfileAllocationTable::Row& alloc_row = alloc_it->second;
    tables::HeapProfileAllocationTable::Row& free_row = free_it->second;
    AddAllocation(seq_id, std::move(alloc_row), std::move(free_row));
  }

  PERFETTO_CHECK(alloc_it == alloc_rows.end() && free_it == free_rows.end());
  sequence_state.pending_allocs.clear();
}

void HeapProfileTracker::FinalizeProfile(
    uint32_t seq_id,
    StackProfileTracker* stack_profile_tracker,
    const StackProfileTracker::InternLookup* intern_lookup) {
  CommitAllocations(seq_id, stack_profile_tracker, intern_lookup);
  stack_profile_tracker->ClearIndices();
}

}  // namespace trace_processor
}  // namespace perfetto
