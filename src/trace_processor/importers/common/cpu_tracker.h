/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CPU_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CPU_TRACKER_H_

#include "perfetto/ext/base/flat_hash_map.h"
#include "src/trace_processor/tables/metadata_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class CpuTracker {
 public:
  explicit CpuTracker(TraceProcessorContext*);
  ~CpuTracker();

  // Maps unique CpuTable::Id from the CPU number of the current machine. Will
  // insert to the cpu table if not seen before.
  tables::CpuTable::Id GetOrCreateCpu(uint32_t cpu);

  // Sets or updates the information for the specified CPU in the CpuTable.
  tables::CpuTable::Id SetCpuInfo(uint32_t cpu,
                                  base::StringView processor,
                                  uint32_t cluster_id);

 private:
  TraceProcessorContext* const context_;

  // Tracks the mapping of CPU number to CpuTable::Id of the current
  // machine.
  base::FlatHashMap</*cpu*/ uint32_t, tables::CpuTable::Id> cpu_ids_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CPU_TRACKER_H_
