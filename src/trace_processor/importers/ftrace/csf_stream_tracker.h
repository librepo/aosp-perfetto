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

enum class CsfOpCode : int {
  NOP = 0x0,
  MOVE = 0x1,
  MOVE32 = 0x2,
  WAIT = 0x3,
  RUN_COMPUTE = 0x4,
  RUN_IDVS = 0x6,
  RUN_FRAGMENT = 0x7,
  RUN_FULLSCREEN = 0x8,
  FINISH_TILING = 0x9,
  FINISH_FRAGMENT = 0xB,
  ADD_IMM32 = 0x10,
  ADD_IMM64 = 0x11,
  UMIN32 = 0x12,
  LOGIC_OP32 = 0x13,
  LOAD_MULTIPLE = 0x14,
  STORE_MULTIPLE = 0x15,
  BRANCH = 0x16,
  SET_SB_ENTRY = 0x17,
  PROGRESS_WAIT = 0x18,
  SET_EXCEPTION_HANDLER = 0x19,
  NEXT_SB_ENTRY = 0x1A,
  SET_STATE = 0x1B,
  SET_STATE_IMM32 = 0x1C,
  SHARED_SB_INC = 0x1E,
  SHARED_SB_DEC = 0x1F,
  CALL = 0x20,
  JUMP = 0x21,
  REQ_RESOURCE = 0x22,
  FLUSH_CACHE2 = 0x24,
  SYNC_ADD32 = 0x25,
  SYNC_SET32 = 0x26,
  SYNC_WAIT32 = 0x27,
  STORE_STATE = 0x28,
  PROT_REGION = 0x29,
  PROGRESS_STORE = 0x2A,
  PROGRESS_LOAD = 0x2B,
  RUN_COMPUTE_INDIRECT = 0x2C,
  ERROR_BARRIER = 0x2F,
  HEAP_SET = 0x30,
  HEAP_OPERATION = 0x31,
  TRACE_POINT = 0x32,
  SYNC_ADD64 = 0x33,
  SYNC_SET64 = 0x34,
  SYNC_WAIT64 = 0x35,
  TRACE_WAIT = 0x36,
  TRACE_RUN_FRAGMENT = 0x37,
  TRACE_RUN_IDVS = 0x38,
  TRACE_RUN_COMPUTE = 0x39,
  TRACE_RUN_FULLSCREEN = 0x3A,
  TRACE_SHARED_SB_DEC = 0x3B,
  TRACE_SHARED_SB_INC = 0x3C,
  ENOP = 0x80
};

class TraceProcessorContext;

class CsfStreamTracker {
 public:
  explicit CsfStreamTracker(TraceProcessorContext*);

  void ParseCsfStreamEvent(protozero::ConstBytes blob);
  void ParseCsgSlotCleaned(int64_t ts, protozero::ConstBytes blob);
  void ParseCsgSlotStarted(int64_t ts, protozero::ConstBytes blob);

 private:
  struct CsfInstruction {
    uint64_t instr;
    int64_t ts;
    uint32_t r0;
    uint32_t r1;
    uint32_t r2;
  };

  struct AsyncTask {
    CsfOpCode opcode;
    uint32_t csi;
    int64_t start_ts;
    uint16_t sb_mask;

    union {
      struct {
        uint64_t total_triangle_count;
        uint32_t shader_hash;
        int total_num_jobs;
      } idvs;

      struct {
        uint32_t shader_hash;
        int total_num_jobs;
      } compute;

      struct {
        int width;
        int height;
      } fragment;

      struct {
        int l2_mode;
        int lsc_mode;
        int other_mode;
      } flush_cache;
    } u;
  };

  void InitInternalShaderTable();

  void InsertAsyncTask(uint32_t csg, uint32_t csi, uint64_t instr, int64_t ts, uint32_t r0, uint32_t r1, uint32_t r2);
  void InsertAsyncCacheFlush(uint32_t csg, uint32_t csi, uint64_t instr, int64_t ts, uint16_t sb_entry);
  void CloseStreamEventIfNeeded(uint32_t csg, uint32_t csi, int64_t ts);
  void HandleWaitFinished(uint32_t csg, uint32_t csi, const CsfInstruction& instr, int64_t ts);
  void HandleSharedSbIncFinished(uint32_t csg, uint32_t csi, const CsfInstruction& instr, int64_t ts);
  void HandleSharedSbDecFinished(uint32_t csg, uint32_t csi, const CsfInstruction& instr, int64_t ts);
  void ClearSbMask(uint32_t csg, uint32_t csi, uint16_t sb_mask, int64_t ts);
  void InsertAsyncTaskSlice(uint32_t csg, const AsyncTask& task, int64_t ts);
  bool TryMergeAsyncTask(uint32_t csg, const AsyncTask& task);
  std::string GetShaderHashDisplayName(uint32_t shader_hash);

  std::optional<std::string> GetInstrDisplayName(const CsfInstruction& instr);
  std::optional<std::string> GetTraceWaitDisplayName(const CsfInstruction& instr);
  std::optional<std::string> GetTraceRunIdvsDisplayName(const CsfInstruction& instr);
  std::optional<std::string> GetTraceRunComputeDisplayName(const CsfInstruction& instr);
  std::string GetAsyncTaskDisplayName(const AsyncTask& task);

  struct CsgData {
    std::vector<std::optional<CsfInstruction>> active_stream_events;
    std::vector<AsyncTask> active_async_tasks;
    std::vector<int64_t> prev_async_ts_end; // one per depth
    std::vector<TrackId> track_ids;
  };

  std::vector<CsgData> csg_data;

  TraceProcessorContext* context_;
  const StringId csf_stream_scope_id_;
  const StringId csf_stream_desc_id_;

  std::unordered_map<uint32_t, const char *> internal_shader_table_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_
