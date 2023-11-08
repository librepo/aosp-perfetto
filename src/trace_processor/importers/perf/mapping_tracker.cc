/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/importers/perf/mapping_tracker.h"

#include <optional>
#include <string>
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/perf/address_range_map.h"
#include "src/trace_processor/importers/perf/features.h"
#include "src/trace_processor/importers/perf/perf_record_tokenizer.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {
namespace {
using perf_file::AddressRange;
using perf_file::FeatureBuildId;

bool IsInKernel(protos::pbzero::Profiling::CpuMode cpu_mode) {
  switch (cpu_mode) {
    case protos::pbzero::Profiling::MODE_UNKNOWN:
      PERFETTO_CHECK(false);
    case protos::pbzero::Profiling::MODE_GUEST_KERNEL:
    case protos::pbzero::Profiling::MODE_KERNEL:
      return true;
    case protos::pbzero::Profiling::MODE_USER:
    case protos::pbzero::Profiling::MODE_HYPERVISOR:
    case protos::pbzero::Profiling::MODE_GUEST_USER:
      return false;
  }
  PERFETTO_CHECK(false);
}
}  // namespace

void MappingTracker::AddMapping(protos::pbzero::Profiling::CpuMode cpu_mode,
                                const Mapping& mapping) {
  AddressRange range{mapping.addr, mapping.addr + mapping.len};
  if (IsInKernel(cpu_mode)) {
    kernel_mappings_.RemoveOverlapsAndInsert(range, std::move(mapping));
  } else {
    processes_[mapping.pid].RemoveOverlapsAndInsert(range, std::move(mapping));
  }
}

std::optional<tables::StackProfileMappingTable::Id> MappingTracker::FindMapping(
    uint32_t pid,
    const PerfFrame& frame) {
  return IsInKernel(frame.cpu_mode) ? FindKernelMapping(frame.ip)
                                    : FindUserMapping(pid, frame.ip);
}

std::optional<tables::StackProfileMappingTable::Id>
MappingTracker::FindUserMapping(uint32_t pid, uint64_t pc) {
  auto* proc = processes_.Find(pid);
  if (!proc) {
    return std::nullopt;
  }

  auto* map = proc->Find(pc);
  if (!map) {
    return std::nullopt;
  }
  return InsertMapping(*map);
}

std::optional<tables::StackProfileMappingTable::Id>
MappingTracker::FindKernelMapping(uint64_t pc) {
  auto* map = kernel_mappings_.Find(pc);
  if (!map) {
    return std::nullopt;
  }
  return InsertMapping(*map);
}

void MappingTracker::AddBuildIds(const std::vector<FeatureBuildId> build_ids) {
  base::FlatHashMap<base::StringView, const std::string*> lookup;
  for (const auto& entry : build_ids) {
    lookup.Insert(base::StringView(entry.filename), &entry.build_id);
  }
  StringId empty_str = context_.storage->InternString("");
  for (auto mapping = context_.storage->mutable_stack_profile_mapping_table()
                          ->IterateRows();
       mapping; ++mapping) {
    if (mapping.build_id() != empty_str) {
      continue;
    }
    if (auto* build_id =
            lookup.Find(context_.storage->GetString(mapping.name()));
        build_id) {
      mapping.set_build_id(context_.storage->InternString(
          base::StringView(base::ToHex(**build_id))));
    }
  }
}

tables::StackProfileMappingTable::Id MappingTracker::InsertMapping(
    const Mapping& mapping) {
  tables::StackProfileMappingTable::Row row{
      context_.storage->InternString(
          base::StringView(mapping.build_id.value_or(""))),
      static_cast<int64_t>(mapping.pgoff),
      0,
      static_cast<int64_t>(mapping.addr),
      static_cast<int64_t>(mapping.addr + mapping.len),
      0,
      context_.storage->InternString(base::StringView(mapping.filename))};

  if (auto* id = mapping_index_.Find(row); id != nullptr) {
    return *id;
  }

  auto id =
      context_.storage->mutable_stack_profile_mapping_table()->Insert(row).id;
  mapping_index_.Insert(row, id);
  return id;
}

}  // namespace trace_processor
}  // namespace perfetto
