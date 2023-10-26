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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_MAPPING_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_MAPPING_TRACKER_H_

#include <cstdint>
#include <map>
#include <optional>

#include "perfetto/ext/base/flat_hash_map.h"
#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"
#include "src/trace_processor/importers/perf/address_range_map.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {
struct FeatureBuildId;
}

struct PerfFrame;

class MappingTracker {
 public:
  struct Mapping {
    uint32_t pid;
    uint32_t tid;
    uint64_t addr;
    uint64_t len;
    uint64_t pgoff;
    std::string filename;
    std::optional<std::string> build_id;
  };

  explicit MappingTracker(TraceProcessorContext* context)
      : context_(*context) {}

  void AddMapping(protos::pbzero::Profiling::CpuMode cpu_mode,
                  const Mapping& mapping);

  std::optional<tables::StackProfileMappingTable::Id> FindMapping(
      uint32_t pid,
      const PerfFrame& frame);

  std::optional<tables::StackProfileMappingTable::Id> FindUserMapping(
      uint32_t pid,
      uint64_t pc);
  std::optional<tables::StackProfileMappingTable::Id> FindKernelMapping(
      uint64_t pc);

  void AddBuildIds(const std::vector<perf_file::FeatureBuildId> build_ids);

 private:
  tables::StackProfileMappingTable::Id InsertMapping(const Mapping& mapping);

  TraceProcessorContext& context_;
  base::FlatHashMap<uint32_t, perf_file::AddressRangeMap<Mapping>> processes_;
  perf_file::AddressRangeMap<Mapping> kernel_mappings_;
  base::FlatHashMap<tables::StackProfileMappingTable::Row,
                    tables::StackProfileMappingTable::Id>
      mapping_index_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_MAPPING_TRACKER_H_
