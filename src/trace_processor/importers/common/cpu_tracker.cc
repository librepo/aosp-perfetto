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

#include "src/trace_processor/importers/common/cpu_tracker.h"

#include "perfetto/base/logging.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

CpuTracker::CpuTracker(TraceProcessorContext* context) : context_(context) {}
CpuTracker::~CpuTracker() = default;

tables::CpuTable::Id CpuTracker::GetOrCreateCpu(uint32_t cpu) {
  if (cpu < cpu_ids_.size() && cpu_ids_[cpu].first)
    return cpu_ids_[cpu].second;

  if (cpu >= cpu_ids_.size())
    cpu_ids_.resize(cpu + 1);

  tables::CpuTable::Row cpu_row;
  cpu_row.cpu = cpu;
  cpu_row.machine_id = context_->machine_id();

  tables::CpuTable::Id cpu_row_id =
      context_->storage->mutable_cpu_table()->Insert(cpu_row).id;
  cpu_ids_[cpu] = std::make_pair(true, cpu_row_id);
  return cpu_row_id;
}

tables::CpuTable::Id CpuTracker::SetCpuInfo(uint32_t cpu,
                                            base::StringView processor,
                                            uint32_t cluster_id) {
  auto cpu_id = GetOrCreateCpu(cpu);

  auto cpu_row = context_->storage->mutable_cpu_table()->FindById(cpu_id);
  PERFETTO_DCHECK(cpu_row.has_value());

  if (!processor.empty()) {
    auto string_id = context_->storage->InternString(processor);
    cpu_row->set_processor(string_id);
  }
  cpu_row->set_cluster_id(cluster_id);

  return cpu_id;
}

}  // namespace trace_processor
}  // namespace perfetto
