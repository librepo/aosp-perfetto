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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_

#include <string>
#include <unordered_map>

#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/util/descriptors.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class CsfStreamTracker {
 public:
  explicit CsfStreamTracker(TraceProcessorContext*);

  void ParseCsfStreamEvent(protozero::ConstBytes blob);
  void ParseCsgSlotCleaned(int64_t ts, protozero::ConstBytes blob);

 private:
  struct CsfInstruction {
    uint64_t instr;
    int64_t ts;
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
  };

  struct AsyncTask {
    uint64_t instr;
    uint32_t csi;
    int64_t start_ts;
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;

    bool operator<(const AsyncTask& b) const {
      return start_ts < b.start_ts;
    }
  };

  struct AsyncTaskData {
    uint16_t sb_mask;
    int64_t end_ts;
  };

  void InsertAsyncTask(uint32_t csg, uint32_t csi, uint64_t instr, int64_t ts, uint32_t r0, uint32_t r1, uint32_t r2);
  void CloseStreamEventIfNeeded(uint32_t csg, uint32_t csi, int64_t ts);
  void HandleWaitFinished(uint32_t csg, uint32_t csi, const CsfInstruction& instr, int64_t ts);
  void ClearSbMask(uint32_t csg, uint32_t csi, uint16_t sb_mask, int64_t ts);
  void InsertAsyncTaskSlice(uint32_t csg, const AsyncTask& task, int64_t ts);

  struct CsgData {
    std::vector<std::optional<CsfInstruction>> active_stream_events;
    std::map<AsyncTask, AsyncTaskData> active_async_tasks;
    std::vector<int64_t> prev_async_ts_end; // one per depth
    std::vector<TrackId> track_ids;
  };

  std::vector<CsgData> csg_data;

  TraceProcessorContext* context_;
  const StringId csf_stream_scope_id_;
  const StringId csf_stream_desc_id_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_
