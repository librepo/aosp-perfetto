/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ACTIVE_PROCESSES_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ACTIVE_PROCESSES_TRACKER_H_

#include <set>
#include <vector>
#include "perfetto/ext/base/optional.h"

#include "perfetto/ext/base/flat_hash_map.h"

namespace perfetto {
namespace trace_processor {

struct ProcessWithDataLoss {
  int32_t pid;
  // If not nullopt, the process data is reliable from this point until
  // the end of the trace.
  base::Optional<int64_t> reliable_from;
};

// Tracks ActiveProcesses metadata packets from ChromeTrackEvent,
// and process descriptors.
// Computes a list of processes with missing data based on this information.
class ActiveProcessesTracker {
 public:
  void AddActiveProcessMetadata(int32_t pid, int64_t timestamp) {
    process_data_[pid].metadata_timestamps.insert(timestamp);
  }
  void AddProcessDescriptor(int32_t pid, int64_t timestamp) {
    process_data_[pid].descriptor_timestamps.insert(timestamp);
  }
  std::vector<ProcessWithDataLoss> GetProcessesWithDataLoss() const;

 private:
  struct ProcessData {
    std::set<int64_t> metadata_timestamps;
    std::set<int64_t> descriptor_timestamps;
  };

  base::FlatHashMap<int32_t /*pid*/, ProcessData> process_data_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_ACTIVE_PROCESSES_TRACKER_H_
