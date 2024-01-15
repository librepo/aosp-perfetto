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

#include "src/trace_processor/importers/proto/profile_packet_sequence_state.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/address_range.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/stack_profile_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/importers/proto/profile_packet_utils.h"
#include "src/trace_processor/storage/stats.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {
namespace {
const char kArtHeapName[] = "com.android.art";
}

void ProfilePacketSequenceState::SetProfilePacketIndex(uint64_t index) {
  bool dropped_packet = false;
  // heapprofd starts counting at index = 0.
  if (!prev_index.has_value() && index != 0) {
    dropped_packet = true;
  }

  if (prev_index.has_value() && *prev_index + 1 != index) {
    dropped_packet = true;
  }

  if (dropped_packet) {
    if (prev_index.has_value()) {
      PERFETTO_ELOG("Missing packets between %" PRIu64 " and %" PRIu64,
                    *prev_index, index);
    } else {
      PERFETTO_ELOG("Invalid first packet index %" PRIu64 " (!= 0)", index);
    }

    sequence_state_.context()->storage->IncrementStats(
        stats::heapprofd_missing_packet);
  }
  prev_index = index;
}

void ProfilePacketSequenceState::AddString(SourceStringId id,
                                           base::StringView str) {
  strings_.Insert(id, str.ToStdString());
}

void ProfilePacketSequenceState::AddMapping(SourceMappingId id,
                                            const SourceMapping& mapping) {
  StackProfileTracker::CreateMappingParams params;
  if (std::string* str = strings_.Find(mapping.build_id); str) {
    params.build_id = base::StringView(*str);
  } else {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_string_id);
    return;
  }
  params.exact_offset = mapping.exact_offset;
  params.start_offset = mapping.start_offset;
  params.range = AddressRange(mapping.start, mapping.end);
  params.load_bias = mapping.load_bias;

  std::vector<base::StringView> path_components;
  path_components.reserve(mapping.name_ids.size());
  for (SourceStringId string_id : mapping.name_ids) {
    if (std::string* str = strings_.Find(string_id); str) {
      path_components.push_back(base::StringView(*str));
    } else {
      sequence_state_.context()->storage->IncrementStats(
          stats::stackprofile_invalid_string_id);
      return;
    }
  }
  std::string path = ProfilePacketUtils::MakeMappingName(path_components);
  params.name = base::StringView(path);
  MappingId mapping_id =
      sequence_state_.context()->stack_profile_tracker->InternMapping(params);
  mappings_.Insert(id, mapping_id);
}

void ProfilePacketSequenceState::AddFrame(SourceFrameId id,
                                          const SourceFrame& frame) {
  MappingId* mapping_id = mappings_.Find(frame.mapping_id);
  if (!mapping_id) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_mapping_id);
    return;
  }

  std::string* function_name = strings_.Find(frame.name_id);
  if (!function_name) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_invalid_string_id);
    return;
  }

  FrameId frame_id =
      sequence_state_.context()->stack_profile_tracker->InternNotJittedFrame(
          base::StringView(*function_name), *mapping_id, frame.rel_pc);
  frames_.Insert(id, frame_id);
}

void ProfilePacketSequenceState::AddCallstack(
    SourceCallstackId id,
    const SourceCallstack& callstack) {
  std::optional<CallsiteId> parent_callsite_id;
  uint32_t depth = 0;
  for (SourceFrameId source_frame_id : callstack) {
    FrameId* frame_id = frames_.Find(source_frame_id);
    if (!frame_id) {
      sequence_state_.context()->storage->IncrementStats(
          stats::stackprofile_invalid_frame_id);
      return;
    }
    parent_callsite_id =
        sequence_state_.context()->stack_profile_tracker->InternCallsite(
            parent_callsite_id, *frame_id, depth);
    ++depth;
  }

  if (!parent_callsite_id) {
    sequence_state_.context()->storage->IncrementStats(
        stats::stackprofile_empty_callstack);
    return;
  }

  callstacks_.Insert(id, *parent_callsite_id);
}

void ProfilePacketSequenceState::StoreAllocation(
    const SourceAllocation& alloc) {
  pending_allocs_.push_back(std::move(alloc));
}

void ProfilePacketSequenceState::CommitAllocations() {
  for (const SourceAllocation& alloc : pending_allocs_)
    AddAllocation(alloc);
  pending_allocs_.clear();
}

void ProfilePacketSequenceState::FinalizeProfile() {
  CommitAllocations();
  strings_.Clear();
  mappings_.Clear();
  frames_.Clear();
  callstacks_.Clear();
}

FrameId ProfilePacketSequenceState::GetDatabaseFrameIdForTesting(
    SourceFrameId source_frame_id) {
  FrameId* frame_id = frames_.Find(source_frame_id);
  if (!frame_id) {
    PERFETTO_DLOG("Invalid frame.");
    return {};
  }
  return *frame_id;
}

void ProfilePacketSequenceState::AddAllocation(const SourceAllocation& alloc) {
  const UniquePid upid =
      sequence_state_.context()->process_tracker->GetOrCreateProcess(
          static_cast<uint32_t>(alloc.pid));
  auto opt_callstack_id = FindOrInsertCallstack(upid, alloc.callstack_id);
  if (!opt_callstack_id)
    return;

  CallsiteId callstack_id = *opt_callstack_id;

  tables::HeapProfileAllocationTable::Row alloc_row{
      alloc.timestamp,
      upid,
      alloc.heap_name,
      callstack_id,
      static_cast<int64_t>(alloc.alloc_count),
      static_cast<int64_t>(alloc.self_allocated)};

  tables::HeapProfileAllocationTable::Row free_row{
      alloc.timestamp,
      upid,
      alloc.heap_name,
      callstack_id,
      -static_cast<int64_t>(alloc.free_count),
      -static_cast<int64_t>(alloc.self_freed)};

  auto prev_alloc_it = prev_alloc_.find({upid, callstack_id});
  if (prev_alloc_it == prev_alloc_.end()) {
    std::tie(prev_alloc_it, std::ignore) =
        prev_alloc_.emplace(std::make_pair(upid, callstack_id),
                            tables::HeapProfileAllocationTable::Row{});
  }

  tables::HeapProfileAllocationTable::Row& prev_alloc = prev_alloc_it->second;

  auto prev_free_it = prev_free_.find({upid, callstack_id});
  if (prev_free_it == prev_free_.end()) {
    std::tie(prev_free_it, std::ignore) =
        prev_free_.emplace(std::make_pair(upid, callstack_id),
                           tables::HeapProfileAllocationTable::Row{});
  }

  tables::HeapProfileAllocationTable::Row& prev_free = prev_free_it->second;

  std::set<CallsiteId>& callstacks_for_source_callstack_id =
      seen_callstacks_[SourceAllocationIndex{upid, alloc.callstack_id,
                                             alloc.heap_name}];
  bool new_callstack;
  std::tie(std::ignore, new_callstack) =
      callstacks_for_source_callstack_id.emplace(callstack_id);

  if (new_callstack) {
    alloc_correction_[alloc.callstack_id] = prev_alloc;
    free_correction_[alloc.callstack_id] = prev_free;
  }

  auto alloc_correction_it = alloc_correction_.find(alloc.callstack_id);
  if (alloc_correction_it != alloc_correction_.end()) {
    const auto& alloc_correction = alloc_correction_it->second;
    alloc_row.count += alloc_correction.count;
    alloc_row.size += alloc_correction.size;
  }

  auto free_correction_it = free_correction_.find(alloc.callstack_id);
  if (free_correction_it != free_correction_.end()) {
    const auto& free_correction = free_correction_it->second;
    free_row.count += free_correction.count;
    free_row.size += free_correction.size;
  }

  tables::HeapProfileAllocationTable::Row alloc_delta = alloc_row;
  tables::HeapProfileAllocationTable::Row free_delta = free_row;

  alloc_delta.count -= prev_alloc.count;
  alloc_delta.size -= prev_alloc.size;

  free_delta.count -= prev_free.count;
  free_delta.size -= prev_free.size;

  if (alloc_delta.count < 0 || alloc_delta.size < 0 || free_delta.count > 0 ||
      free_delta.size > 0) {
    PERFETTO_DLOG("Non-monotonous allocation.");
    sequence_state_.context()->storage->IncrementIndexedStats(
        stats::heapprofd_malformed_packet, static_cast<int>(upid));
    return;
  }

  // Dump at max profiles do not have .count set.
  if (alloc_delta.count || alloc_delta.size) {
    sequence_state_.context()
        ->storage->mutable_heap_profile_allocation_table()
        ->Insert(alloc_delta);
  }

  // ART only reports allocations, and not frees. This throws off our logic
  // that assumes that if a new object was allocated with the same address,
  // the old one has to have been freed in the meantime.
  // See HeapTracker::RecordMalloc in bookkeeping.cc.
  if (sequence_state_.context()->storage->GetString(alloc.heap_name) !=
          kArtHeapName &&
      (free_delta.count || free_delta.size)) {
    sequence_state_.context()
        ->storage->mutable_heap_profile_allocation_table()
        ->Insert(free_delta);
  }

  prev_alloc = alloc_row;
  prev_free = free_row;
}

std::optional<CallsiteId> ProfilePacketSequenceState::FindOrInsertCallstack(
    UniquePid upid,
    uint64_t iid) {
  if (CallsiteId* id = callstacks_.Find(iid); id) {
    return *id;
  }
  return sequence_state_.stack_profile_sequence_state().FindOrInsertCallstack(
      upid, iid);
}

}  // namespace trace_processor
}  // namespace perfetto
