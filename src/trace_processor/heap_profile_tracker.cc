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

#include "src/trace_processor/trace_processor_context.h"

#include "perfetto/base/logging.h"

namespace perfetto {
namespace trace_processor {

HeapProfileTracker::HeapProfileTracker() = default;
HeapProfileTracker::~HeapProfileTracker() = default;

void HeapProfileTracker::AddString(ProfileIndex pidx,
                                   SourceStringId id,
                                   StringId str) {
  string_map_.emplace(std::make_pair(pidx, id), str);
}

void HeapProfileTracker::AddMapping(ProfileIndex pidx,
                                    SourceMappingId id,
                                    const SourceMapping& mapping) {
  auto name_it = string_map_.find({pidx, mapping.name_id});
  PERFETTO_CHECK(name_it != string_map_.end());
  const StringId& name_id = name_it->second;

  auto build_id_it = string_map_.find({pidx, mapping.build_id});
  PERFETTO_CHECK(build_id_it != string_map_.end());
  const StringId& build_id = build_id_it->second;

  int64_t cur_row =
      FindOrInsertSourceMapping(build_id, static_cast<int64_t>(mapping.offset),
                                static_cast<int64_t>(mapping.start),
                                static_cast<int64_t>(mapping.end), name_id);
  mappings_.emplace(std::make_pair(pidx, id), cur_row);
}

void HeapProfileTracker::AddFrame(ProfileIndex pidx,
                                  SourceFrameId id,
                                  const SourceFrame& frame) {
  auto it = string_map_.find({pidx, frame.name_id});
  PERFETTO_CHECK(it != string_map_.end());
  const StringId& str_id = it->second;

  auto mapping_it = mappings_.find({pidx, frame.mapping_id});
  PERFETTO_CHECK(mapping_it != mappings_.end());
  int64_t mapping_row = mapping_it->second;

  int64_t cur_row = FindOrInsertSourceFrame(str_id, mapping_row,
                                            static_cast<int64_t>(frame.rel_pc));
  frames_.emplace(std::make_pair(pidx, id), cur_row);
}

int64_t HeapProfileTracker::FindOrInsertSourceMapping(StringId build_id,
                                                      int64_t offset,
                                                      int64_t start,
                                                      int64_t end,
                                                      StringId name_id) {
  for (size_t i = 0; i < heap_profile_.mapping_build_id.size(); ++i) {
    if (build_id == heap_profile_.mapping_build_id[i] &&
        static_cast<int64_t>(offset) == heap_profile_.mapping_offset[i] &&
        static_cast<int64_t>(start) == heap_profile_.mapping_start[i] &&
        static_cast<int64_t>(end) == heap_profile_.mapping_end[i] &&
        name_id == heap_profile_.mapping_name[i]) {
      return static_cast<int64_t>(i);
    }
  }

  heap_profile_.mapping_build_id.emplace_back(build_id);
  heap_profile_.mapping_offset.emplace_back(offset);
  heap_profile_.mapping_start.emplace_back(start);
  heap_profile_.mapping_end.emplace_back(end);
  heap_profile_.mapping_name.emplace_back(name_id);
  return static_cast<int64_t>(heap_profile_.mapping_build_id.size()) - 1;
}

int64_t HeapProfileTracker::FindOrInsertSourceFrame(StringId name_id,
                                                    int64_t mapping_row,
                                                    int64_t rel_pc) {
  for (size_t i = 0; i < heap_profile_.function_name.size(); ++i) {
    if (name_id == heap_profile_.function_name[i] &&
        mapping_row == heap_profile_.function_mapping[i] &&
        rel_pc == heap_profile_.function_rel_pc[i]) {
      return static_cast<int64_t>(i);
    }
  }

  heap_profile_.function_name.emplace_back(name_id);
  heap_profile_.function_mapping.emplace_back(mapping_row);
  heap_profile_.function_rel_pc.emplace_back(rel_pc);
  return static_cast<int64_t>(heap_profile_.function_name.size()) - 1;
}

void HeapProfileTracker::AddCallstack(ProfileIndex pidx,
                                      SourceCallstackId id,
                                      const SourceCallstack& frame_ids) {
  int64_t parent_id = 0;
  for (size_t depth = 0; depth < frame_ids.size(); ++depth) {
    std::vector<uint64_t> frame_subset = frame_ids;
    frame_subset.resize(depth + 1);
    auto self_it = callstacks_from_frames_.find({pidx, frame_subset});
    if (self_it != callstacks_from_frames_.end()) {
      parent_id = self_it->second;
      continue;
    }

    uint64_t frame_id = frame_ids[depth];
    auto it = frames_.find({pidx, frame_id});
    if (it == frames_.end()) {
      PERFETTO_DFATAL("Unknown frames.");
      return;
    }
    int64_t frame_row = it->second;
    int64_t self_id =
        FindOrInsertCallsite(static_cast<int64_t>(depth), parent_id, frame_row);
    callstacks_.emplace(std::make_pair(pidx, id), self_id);
    parent_id = self_id;
  }
}

int64_t HeapProfileTracker::FindOrInsertCallsite(int64_t depth,
                                                 int64_t parent_id,
                                                 int64_t frame_row) {
  for (size_t i = 0; i < heap_profile_.callsite_frame_depth.size(); ++i) {
    if (depth == heap_profile_.callsite_frame_depth[i] &&
        parent_id == heap_profile_.callsite_parent_callsite_id[i] &&
        frame_row == heap_profile_.callsite_frame_id[i]) {
      return static_cast<int64_t>(i);
    }
  }
  heap_profile_.callsite_frame_depth.emplace_back(depth);
  heap_profile_.callsite_parent_callsite_id.emplace_back(parent_id);
  heap_profile_.callsite_frame_id.emplace_back(frame_row);
  return static_cast<int64_t>(heap_profile_.callsite_frame_depth.size()) - 1;
}

void HeapProfileTracker::AddAllocation(ProfileIndex pidx,
                                       const SourceAllocation& alloc) {
  auto it = callstacks_.find({pidx, alloc.callstack_id});
  if (it == callstacks_.end()) {
    PERFETTO_DFATAL("Unknown callstack");
    return;
  }

  heap_profile_.alloc_ts.emplace_back(alloc.timestamp);
  heap_profile_.alloc_pid.emplace_back(alloc.pid);
  heap_profile_.alloc_callsite_id.emplace_back(it->second);
  heap_profile_.alloc_count.emplace_back(alloc.alloc_count);
  heap_profile_.alloc_size.emplace_back(alloc.self_allocated);

  heap_profile_.alloc_ts.emplace_back(alloc.timestamp);
  heap_profile_.alloc_pid.emplace_back(alloc.pid);
  heap_profile_.alloc_callsite_id.emplace_back(it->second);
  heap_profile_.alloc_count.emplace_back(-alloc.free_count);
  heap_profile_.alloc_size.emplace_back(-alloc.self_freed);
}

}  // namespace trace_processor
}  // namespace perfetto
