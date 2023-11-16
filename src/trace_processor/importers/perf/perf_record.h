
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_RECORD_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_RECORD_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "local_perf_event.h"

#include "perfetto/base/logging.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"
#include "src/trace_processor/tables/profiler_tables_py.h"

namespace perfetto {
namespace trace_processor {

enum class CpuMode {
  kUnknown,
  kKernel,
  kUser,
  kHypervisor,
  kGuestKernel,
  kGuestUser,
};

struct PerfRecord {
  int64_t timestamp;
  uint64_t id;
  uint32_t cpu;
  uint32_t pid;
  uint32_t tid;
  protos::pbzero::Profiling::CpuMode cpu_mode;
  std::optional<tables::StackProfileCallsiteTable::Id> callsite_id;

  std::optional<uint64_t> period;
  struct ReadGroup {
    std::optional<uint64_t> event_id;
    uint64_t value;
  };
  std::vector<ReadGroup> read;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_RECORD_H_
