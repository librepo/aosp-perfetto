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

// Only for internal use, has no equivalent enum in driver
enum class KcpuOpcode : int {
  FENCE_WAIT,
  FENCE_SET,
  SYNC_WAIT,
  SYNC_SET
};

// Only for internal use, has no equivalent enum in driver
enum class CpuOpcode : int {
  SYNC_WAIT,
  SYNC_SET
};

class TraceProcessorContext;

class CsfStreamTracker {
 public:
  explicit CsfStreamTracker(TraceProcessorContext*);

  void ParseCsfEvent(int64_t ts, uint32_t field_id, protozero::ConstBytes blob);
  void ParseUmdEvent(int64_t ts, uint32_t pid, base::StringView event_data);

  void ParseCsfStreamEvent(protozero::ConstBytes blob);
  void ParseCsgSlotCleaned(int64_t ts, protozero::ConstBytes blob);
  void ParseCsgSlotStarted(int64_t ts, protozero::ConstBytes blob);

 private:
  struct CsfInstruction {
    CsfOpCode opcode;
    uint64_t instr_data;
    int64_t ts;
    std::string display_name;

    union {
      struct {
        uint64_t addr;
        int64_t max_lifetime;
      } sync_op;
    } u;
  };

  struct KcpuInstruction {
    KcpuOpcode opcode;
    int64_t ts;
    std::string display_name;

    union {
      struct {
        uint64_t addr;
      } sync_op;
    } u;
  };

  struct CpuInstruction {
    CpuOpcode opcode;
    int64_t ts;
    std::string display_name;

    union {
      struct {
        uint64_t addr;
      } sync_op;
    } u;
  };

  struct GpuJob {
    CsfOpCode opcode; // TODO: decouple this from CSF instructions
    uint32_t csi;
    int64_t start_ts;
    uint16_t sb_mask;

    union {
      struct {
        uint64_t total_triangle_count;
        uint32_t shader_hash;
        uint32_t td_hash;
        int total_num_jobs;
      } idvs;

      struct {
        uint32_t shader_hash;
        int total_num_jobs;
        int wg_size_x;
        int wg_size_y;
        int wg_size_z;
        bool can_merge_wg;
        int job_size_x;
        int job_size_y;
        int job_size_z;
        int task_increment;
        int task_axis;
      } compute;

      struct {
        int width;
        int height;
        uint32_t td_hash;
      } fragment;

      struct {
        int l2_mode;
        int lsc_mode;
        int other_mode;
      } flush_cache;

      struct {
        uint32_t shader_hash;
        uint32_t td_hash;
      } fullscreen;
    } u;
  };

  struct CshwifData {
    TrackId track_id;
    std::optional<std::string> current_data;
    std::optional<int64_t> current_start_time;
  };

  struct IteratorData {
    TrackId track_id;
    std::optional<std::string> current_data;
    std::optional<int64_t> current_start_time;
  };

  struct CpuQueueData {
    std::optional<CpuInstruction> active_event;
    TrackId track_id;
  };

  struct TileHeapWriter {
    int64_t ts;
    SliceId slice_id;
  };

  struct PerCsgData {
    std::vector<std::optional<CsfInstruction>> active_stream_events;
    std::vector<GpuJob> active_gpu_jobs;
    std::vector<std::pair<CsfInstruction, uint32_t>> active_indirect_sb_incs;  // instr, csi
    std::vector<int64_t> prev_job_ts_end; // one per depth
    std::vector<TrackId> job_track_ids;
    std::vector<TrackId> csi_track_ids;
    std::unordered_map<uint64_t, std::vector<TileHeapWriter>> tile_writers;
  };

  struct PerProcessData {
    std::vector<std::optional<KcpuInstruction>> active_kcpu_events;
    std::vector<TrackId> kcpu_track_ids;
    std::unordered_map<uint32_t, std::unique_ptr<PerCsgData>> csg_data;
  };

  struct SyncObjectSlice {
    int64_t ts;
    SliceId slice_id;
  };

  struct SyncObjectData {
    std::unordered_map<uint64_t, std::vector<SyncObjectSlice>> waits;
    std::unordered_map<uint64_t, std::vector<SyncObjectSlice>> sets;
    std::unordered_map<uint64_t, std::vector<int64_t>> inits;
  };

  void InitInternalShaderTable();

  std::string GetShaderHashDisplayName(uint32_t shader_hash);
  std::optional<std::string> GetInstrDisplayName(uint64_t instr);
  std::optional<std::string> GetTraceWaitDisplayName(uint64_t instr);
  std::string GetGpuJobDisplayName(const GpuJob& job);
  std::string GetCshwifName(int32_t pid, uint32_t csi, uint32_t csg, uint32_t kctx_id, uint32_t state);
  std::string GetIteratorStateName(int32_t pid, uint32_t csg, uint32_t kctx_id, uint32_t state);
  std::string GetProcessName(int32_t pid);

  void HandleCacheFlush(protozero::ConstBytes blob);
  void HandleCshwifEvent(protozero::ConstBytes blob);
  void HandleEmulatedInstruction(protozero::ConstBytes blob);
  void HandleIteratorEvent(protozero::ConstBytes blob);
  void HandleRunCompute(protozero::ConstBytes blob);
  void HandleRunFragment(protozero::ConstBytes blob);
  void HandleRunFullscreen(protozero::ConstBytes blob);
  void HandleRunIdvs(protozero::ConstBytes blob);
  void HandleScoreboardZero(protozero::ConstBytes blob);
  void HandleSyncSet(protozero::ConstBytes blob);
  void HandleSyncWait(protozero::ConstBytes blob);

  void HandleKcpuFenceSet(protozero::ConstBytes blob, int64_t ts);
  void HandleKcpuFenceWait(protozero::ConstBytes blob, int64_t ts);
  void HandleKcpuSyncSet(protozero::ConstBytes blob, int64_t ts);
  void HandleKcpuSyncWait(protozero::ConstBytes blob, int64_t ts);

  UniquePid GetUPid(int32_t pid);
  UniqueTid GetUTid(int32_t tid);
  PerProcessData& GetProcessData(UniquePid pid, uint32_t kctx_id);
  PerCsgData& GetCsgData(UniquePid pid, uint32_t kctx_id, uint32_t csg);
  CpuQueueData& GetCpuQueueData(UniqueTid tid);
  CshwifData& GetCshwifData(uint64_t index);
  IteratorData& GetIteratorData(uint32_t type, uint32_t index);

  void InsertGpuJob(PerCsgData& csg_data, const GpuJob& job);
  bool TryMergeGpuJob(PerCsgData& csg_data, const GpuJob& job);
  void InsertGpuJobSlice(PerCsgData& csg_data, const GpuJob& job, int64_t end_ts);
  void ClearSbMask(PerCsgData& csg_data, uint32_t csi, uint16_t sb_mask, int64_t ts);
  void OnSharedSbDecFinished(PerCsgData& csg_data, const CsfInstruction& instr, int64_t ts);
  void TerminateActiveSyncInstructions(uint64_t addr, int64_t ts, bool sets, bool waits);

  void InsertCsfInstruction(PerCsgData& csg_data, uint32_t csi, const CsfInstruction& instr);
  void TerminateCurrentCsfInstruction(PerCsgData& csg_data, uint32_t csi, int64_t ts);

  void InsertKcpuInstruction(PerProcessData& process_data, uint32_t queue_id, const KcpuInstruction& instr);
  void TerminateCurrentKcpuInstruction(PerProcessData& process_data, uint32_t queue_id, int64_t ts);

  void InsertCpuInstruction(CpuQueueData& queue_data, const CpuInstruction& instr);
  void TerminateCurrentCpuInstruction(CpuQueueData& queue_data, int64_t ts);

  void TrackSyncWait(uint64_t addr, SliceId slice_id, int64_t end_ts);
  void TrackSyncSet(uint64_t addr, SliceId slice_id, int64_t start_ts);

  void TrackWriteTile(PerCsgData& csg_data, uint64_t addr, SliceId slice_id, int64_t ts);

  TraceProcessorContext* context_;
  const StringId csf_stream_scope_id_;
  const StringId csf_stream_desc_id_;

  std::unordered_map<uint32_t, const char *> internal_shader_table_;
  std::unordered_map<uint64_t, std::unique_ptr<CshwifData>> cshwif_data_;
  std::unordered_map<uint64_t, std::unique_ptr<IteratorData>> iterator_data_;
  std::unordered_map<uint64_t, std::unique_ptr<PerProcessData>> process_data_;
  std::unordered_map<UniqueTid, std::unique_ptr<CpuQueueData>> cpu_queue_data_;
  SyncObjectData sync_data_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_CSF_STREAM_TRACKER_H_
