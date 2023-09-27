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

#include <sstream>

#include "src/trace_processor/importers/ftrace/csf_stream_tracker.h"

#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/mali.pbzero.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/flow_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/tracks_common.h"
#include "src/trace_processor/importers/common/track_tracker.h"

namespace perfetto {
namespace trace_processor {

static constexpr int NUM_CSIS = 5;
static constexpr int NUM_KCPU_QUEUES = 4;
static constexpr int MAX_ASYNC_DEPTH = 16;

static int64_t GetMaxDuration(CsfOpCode opcode, uint64_t instr) {
  // we know these instructions are very very fast (usually async even) but
  // they are also usually present at the end of a batch of instructions,
  // so if we don't limit the duration they visually stretch over CSG idle periods.
  if (opcode == CsfOpCode::SYNC_SET32 || opcode == CsfOpCode::SYNC_SET64 ||
      opcode == CsfOpCode::SYNC_ADD32 || opcode == CsfOpCode::SYNC_ADD64) {
    return 100000;
  }

  if (opcode == CsfOpCode::TRACE_SHARED_SB_INC) {
    bool indirect = ((instr >> 52) & 1) != 0;
    if (indirect) {
      return 100000;
    }
  }

  return std::numeric_limits<int64_t>::max();
}

static int64_t GetMaxDuration(KcpuOpcode opcode) {
  if (opcode == KcpuOpcode::SYNC_SET || opcode == KcpuOpcode::FENCE_SET) {
    return 100000;
  }

  return std::numeric_limits<int64_t>::max();
}

static int64_t GetMaxDuration(CpuOpcode opcode) {
  if (opcode == CpuOpcode::SYNC_SET) {
    return 100000;
  }

  return std::numeric_limits<int64_t>::max();
}

std::string CsfStreamTracker::GetShaderHashDisplayName(uint32_t shader_hash) {
  auto it = internal_shader_table_.find(shader_hash);
  if (it != internal_shader_table_.end()) {
    return it->second;
  }

  std::stringstream ss;
  ss << std::hex << shader_hash << std::dec;
  return ss.str();
}

std::optional<std::string> CsfStreamTracker::GetTraceWaitDisplayName(uint64_t instr) {
  std::stringstream ss;

  ss << "WAIT ";

  uint16_t sb_mask = static_cast<uint16_t>((instr >> 16) & 0xFFFF);

  // Waiting for nothing isn't very useful, don't show it
  if (sb_mask == 0) {
    return std::nullopt;
  }

  ss << "0x" << std::hex << sb_mask << std::dec;

  return ss.str();
}

std::optional<std::string> CsfStreamTracker::GetInstrDisplayName(uint64_t instr) {
  CsfOpCode opcode = static_cast<CsfOpCode>(instr >> 56);

  switch (opcode) {
    // These instructions are implemented in HW and should never appear here
    case CsfOpCode::NOP:
    case CsfOpCode::MOVE:
    case CsfOpCode::MOVE32:
    case CsfOpCode::WAIT:
    case CsfOpCode::RUN_COMPUTE:
    case CsfOpCode::RUN_IDVS:
    case CsfOpCode::RUN_FRAGMENT:
    case CsfOpCode::RUN_FULLSCREEN:
    case CsfOpCode::ADD_IMM32:
    case CsfOpCode::ADD_IMM64:
    case CsfOpCode::UMIN32:
    case CsfOpCode::LOGIC_OP32:
    case CsfOpCode::LOAD_MULTIPLE:
    case CsfOpCode::STORE_MULTIPLE:
    case CsfOpCode::BRANCH:
    case CsfOpCode::SET_SB_ENTRY:
    case CsfOpCode::NEXT_SB_ENTRY:
    case CsfOpCode::SET_STATE:
    case CsfOpCode::SET_STATE_IMM32:
    case CsfOpCode::SHARED_SB_INC:
    case CsfOpCode::SHARED_SB_DEC:
    case CsfOpCode::STORE_STATE:
      return "INVALID (native " + std::to_string(static_cast<int>(opcode)) +
             ")";

    // THese instructions should be emitted using custom tracepoints to add metadata
    case CsfOpCode::SYNC_ADD32:
    case CsfOpCode::SYNC_ADD64:
    case CsfOpCode::SYNC_SET32:
    case CsfOpCode::SYNC_SET64:
    case CsfOpCode::SYNC_WAIT32:
    case CsfOpCode::SYNC_WAIT64:
    case CsfOpCode::TRACE_RUN_COMPUTE:
    case CsfOpCode::TRACE_RUN_FRAGMENT:
    case CsfOpCode::TRACE_RUN_FULLSCREEN:
    case CsfOpCode::TRACE_RUN_IDVS:
      return "INVALID (should have custom tracepoint " + std::to_string(static_cast<int>(opcode)) +
             ")";

    // These are interesting, but no special handling needed. Just show the
    // name.
    case CsfOpCode::FINISH_TILING:
      return "FINISH_TILING";
    case CsfOpCode::FINISH_FRAGMENT:
      return "FINISH_FRAGMENT";
    case CsfOpCode::PROGRESS_WAIT:
      return "PROGRESS_WAIT";
    case CsfOpCode::SET_EXCEPTION_HANDLER:
      return "SET_EXCEPTION_HANDLER";
    case CsfOpCode::CALL:
      return "CALL";
    case CsfOpCode::JUMP:
      return "JUMP";
    case CsfOpCode::REQ_RESOURCE:
      return "REQ_RESOURCE";
    case CsfOpCode::FLUSH_CACHE2:
      return "FLUSH_CACHE2";
    case CsfOpCode::PROT_REGION:
      return "PROT_REGION";
    case CsfOpCode::PROGRESS_STORE:
      return "PROGRESS_STORE";
    case CsfOpCode::PROGRESS_LOAD:
      return "PROGRESS_LOAD";
    case CsfOpCode::RUN_COMPUTE_INDIRECT:
      return "RUN_COMPUTE_INDIRECT";
    case CsfOpCode::ERROR_BARRIER:
      return "ERROR_BARRIER";
    case CsfOpCode::HEAP_SET:
      return "HEAP_SET";
    case CsfOpCode::HEAP_OPERATION:
      return "HEAP_OPERATION";
    case CsfOpCode::TRACE_POINT:
      return "TRACE_POINT";
    // I like set/wait more
    case CsfOpCode::TRACE_SHARED_SB_DEC:
      return "SHARED_SB_WAIT " + std::to_string((instr >> 48) & 0xF) + " " + std::to_string((instr >> 52) & 0x1);
    case CsfOpCode::TRACE_SHARED_SB_INC:
      return "SHARED_SB_SET " + std::to_string((instr >> 48) & 0xF) + " " + std::to_string((instr >> 52) & 0x1);
    case CsfOpCode::ENOP:
      return "ENOP";

    case CsfOpCode::TRACE_WAIT:
      return GetTraceWaitDisplayName(instr);
  }

  return "UNHANDLED " + std::to_string(static_cast<int>(opcode));
}

static const char *compute_axis_name(int axis)
{
  switch (axis) {
    case 0: return "X";
    case 1: return "Y";
    case 2: return "Z";
    default: return "?";
  }
}

std::string CsfStreamTracker::GetGpuJobDisplayName(const GpuJob& job) {
  if (job.opcode == CsfOpCode::RUN_IDVS) {
    std::stringstream ss;
    ss << "IDVS " << GetShaderHashDisplayName(job.u.idvs.shader_hash) << " [" << job.u.idvs.total_triangle_count << " Tris]" << " => " << std::hex << job.u.idvs.td_hash << std::dec;
    return ss.str();
  } else if (job.opcode == CsfOpCode::RUN_COMPUTE) {
    std::stringstream ss;
    ss << "COMPUTE " << GetShaderHashDisplayName(job.u.compute.shader_hash) << " | ";
    ss << job.u.compute.job_size_x << ", " << job.u.compute.job_size_y << ", " << job.u.compute.job_size_z << " | ";
    ss << job.u.compute.wg_size_x << ", " << job.u.compute.wg_size_y << ", " << job.u.compute.wg_size_z << " | ";
    ss << compute_axis_name(job.u.compute.task_axis) << " += " << job.u.compute.task_increment;
    return ss.str();
  } else if (job.opcode == CsfOpCode::RUN_FRAGMENT) {
    std::stringstream ss;
    ss << "FRAG " << (job.u.fragment.width + 1) << "x" << (job.u.fragment.height + 1) << " <= " << std::hex << job.u.fragment.td_hash << std::dec;
    return ss.str();
  } else if (job.opcode == CsfOpCode::RUN_FULLSCREEN) {
    std::stringstream ss;
    ss << "FULLSCREEN " << GetShaderHashDisplayName(job.u.fullscreen.shader_hash) << " => " << std::hex << job.u.fullscreen.td_hash << std::dec;
    return ss.str();
  } else if (job.opcode == CsfOpCode::FLUSH_CACHE2) {
    std::stringstream ss;
    ss << "FLUSH [";

    if (job.u.flush_cache.l2_mode == 1) {
      ss << "L2_CLEAN ";
    } else if (job.u.flush_cache.l2_mode == 2) {
      ss << "L2_INVALIDATE ";
    }

    if (job.u.flush_cache.lsc_mode == 1) {
      ss << "LSC_CLEAN ";
    } else if (job.u.flush_cache.lsc_mode == 3) {
      ss << "LSC_INVALIDATE ";
    }

    if (job.u.flush_cache.other_mode == 2) {
      ss << "OTHER_INVALIDATE";
    }

    ss << "]";

    return ss.str();
  }

  return "UNHANDLED " + std::to_string(static_cast<int>(job.opcode));
}

static const char* CsiName(uint32_t csi) {
  switch (csi) {
    case 0:
      return "GPU Compute";
    case 1:
      return "GPU Advanced Geometry";
    case 2:
      return "GPU Geometry";
    case 3:
      return "GPU Fragment";
    case 4:
      return "GPU Transfer";
    default:
      return "GPU Unknown";
  }
}

static const char* IteratorName(uint32_t type) {
  switch (type) {
    case 0: return "Tiler Iterator";
    case 1: return "Compute Iterator";
    case 2: return "Fragment Iterator";
    default: return "Unknown Iterator";
  }
}

std::string CsfStreamTracker::GetCshwifName(int32_t pid, uint32_t csi, uint32_t csg, uint32_t kctx_id, uint32_t state) {
  switch (state) {
    case 0: return "DISABLED";
    case 1: {
      if (pid >= 0) {
        return GetProcessName(pid) + std::string(":") + std::to_string(kctx_id) + " " + CsiName(csi) + " (CSG" + std::to_string(csg) + ")";
      } else {
        return "ENABLED";
      }
    }
    case 2: return "HALTED";
    case 3: return "DISABLING";
    case 4: return "PAUSED";
    default: return "INVALID";
  }
}

std::string CsfStreamTracker::GetIteratorStateName(int32_t pid, uint32_t csg, uint32_t kctx_id, uint32_t state) {
  switch (state) {
    case 0: return "DISABLED";
    case 1: {
      if (pid >= 0) {
        return GetProcessName(pid) + std::string(":") + std::to_string(kctx_id) + " (CSG" + std::to_string(csg) + ")";
      } else {
        return "ENABLED";
      }
    }
    case 2: return "ENABLING";
    case 3: return "PAUSING";
    case 4: return "HALTING";
    case 5: return "DISABLING";
    default: return "INVALID";
  }
}

std::string CsfStreamTracker::GetProcessName(int32_t pid) {
  StringId process_name_id = kNullStringId;

  auto upid = GetUPid(pid);
  auto pid_name_opt = context_->storage->process_table().name()[upid];
  if (pid_name_opt.has_value()) {
    process_name_id = *pid_name_opt;
  }

  if (process_name_id == kNullStringId) {
    return "PID " + std::to_string(pid);
  } else {
    return std::string(context_->storage->string_pool().Get(process_name_id).c_str());
  }
}

CsfStreamTracker::CsfStreamTracker(TraceProcessorContext* context)
    : context_(context),
      csf_stream_scope_id_(context->storage->InternString("csf_stream")),
      csf_stream_desc_id_(
          context->storage->InternString("A CSF stream event")) {
  InitInternalShaderTable();
}

UniquePid CsfStreamTracker::GetUPid(int32_t pid) {
  return context_->process_tracker->GetOrCreateProcess(static_cast<uint32_t>(pid));
}

UniqueTid CsfStreamTracker::GetUTid(int32_t tid) {
  return context_->process_tracker->GetOrCreateThread(static_cast<uint32_t>(tid));
}

CsfStreamTracker::PerProcessData& CsfStreamTracker::GetProcessData(UniquePid pid, uint32_t kctx_id) {
  static constexpr auto kKcpuTrackBlueprint =
    tracks::SliceBlueprint("kcpu_queue",
                           tracks::DimensionBlueprints(
                               tracks::kProcessDimensionBlueprint,
                               tracks::StringDimensionBlueprint("queue_name")
                           ),
                           tracks::DynamicNameBlueprint());

  uint64_t map_key = (static_cast<uint64_t>(kctx_id) << 32) | static_cast<uint32_t>(pid);
  auto it = process_data_.find(map_key);
  if (it != process_data_.end()) {
    return *it->second;
  }

  auto process_data = std::make_unique<PerProcessData>();

  for (int i = 0; i < NUM_KCPU_QUEUES; i++) {
    base::StackString<64> name("KCPU %d: %d", kctx_id, i);
    StringId name_id = context_->storage->InternString(name.c_str());
    process_data->kcpu_track_ids.push_back(context_->track_tracker->InternProcessTrack2(kKcpuTrackBlueprint, pid, tracks::Dimensions(pid, name.string_view()), tracks::DynamicName(name_id)));
  }

  process_data_[map_key] = std::move(process_data);
  return *process_data_[map_key];
}

CsfStreamTracker::PerCsgData& CsfStreamTracker::GetCsgData(UniquePid pid, uint32_t kctx_id, uint32_t csg) {
  static constexpr auto kJobSliceBlueprint =
    tracks::SliceBlueprint("mali_gpu_job",
                           tracks::DimensionBlueprints(
                               tracks::kProcessDimensionBlueprint,
                               tracks::UintDimensionBlueprint("depth"),
                               tracks::StringDimensionBlueprint("gpu_queue_name")
                           ),
                           tracks::DynamicNameBlueprint());

  static constexpr auto kCsiStateBlueprint =
    tracks::SliceBlueprint("mali_csi_state",
                           tracks::DimensionBlueprints(
                               tracks::kProcessDimensionBlueprint,
                               tracks::StringDimensionBlueprint("gpu_queue_name")
                           ),
                           tracks::DynamicNameBlueprint());

  auto& process_data = GetProcessData(pid, kctx_id);
  auto it = process_data.csg_data.find(csg);
  if (it != process_data.csg_data.end()) {
    return *it->second;
  }

  auto csg_data = std::make_unique<PerCsgData>();
  csg_data->active_stream_events.resize(NUM_CSIS, std::nullopt);
  csg_data->prev_job_ts_end.resize(MAX_ASYNC_DEPTH, 0);

  for (size_t i = 0; i < MAX_ASYNC_DEPTH; i++) {
    base::StackString<64> gpu_queue_name("GPU Jobs CSG %d KCTX %d", csg, kctx_id);
    StringId gpu_queue_name_id = context_->storage->InternString(gpu_queue_name.c_str());
    csg_data->job_track_ids.push_back(context_->track_tracker->InternProcessTrack2(kJobSliceBlueprint,
                                                                           pid,
                                                                           tracks::Dimensions(pid, i, gpu_queue_name.string_view()),
                                                                           tracks::DynamicName(gpu_queue_name_id)));
  }

  for (size_t i = 0; i < NUM_CSIS; i++) {
    base::StackString<64> gpu_queue_name("%s CSG %d KCTX %d", CsiName(i), csg, kctx_id);
    StringId gpu_queue_name_id = context_->storage->InternString(gpu_queue_name.c_str());
    csg_data->csi_track_ids.push_back(context_->track_tracker->InternProcessTrack2(kCsiStateBlueprint,
                                                                           pid,
                                                                           tracks::Dimensions(pid, gpu_queue_name.string_view()),
                                                                           tracks::DynamicName(gpu_queue_name_id)));
  }

  process_data.csg_data[csg] = std::move(csg_data);
  return *process_data.csg_data[csg];
}

CsfStreamTracker::CpuQueueData& CsfStreamTracker::GetCpuQueueData(UniqueTid tid) {
  static constexpr auto kCpuQueueBlueprint =
    tracks::SliceBlueprint("mali_cpu_queue",
                           tracks::DimensionBlueprints(
                               tracks::kThreadDimensionBlueprint,
                               tracks::StringDimensionBlueprint("queue_name")
                           ),
                           tracks::StaticNameBlueprint("CPU queue"));

  auto it = cpu_queue_data_.find(tid);
  if (it != cpu_queue_data_.end()) {
    return *it->second;
  }

  auto queue_data = std::make_unique<CpuQueueData>();
  queue_data->active_event = std::nullopt;

  base::StackString<32> name("CPU queue");
  queue_data->track_id = context_->track_tracker->InternTrack(kCpuQueueBlueprint, tracks::Dimensions(tid, name.string_view()));

  cpu_queue_data_[tid] = std::move(queue_data);
  return *cpu_queue_data_[tid];
}

void CsfStreamTracker::InsertGpuJob(PerCsgData& csg_data, const GpuJob& job) {
  if (!TryMergeGpuJob(csg_data, job)) {
    csg_data.active_gpu_jobs.push_back(job);
  }
}

bool CsfStreamTracker::TryMergeGpuJob(PerCsgData& csg_data, const GpuJob& job) {
  for (auto& other_job : csg_data.active_gpu_jobs) {
    if (other_job.opcode == job.opcode && other_job.sb_mask == job.sb_mask) {
      if (job.opcode == CsfOpCode::RUN_IDVS && job.u.idvs.shader_hash == other_job.u.idvs.shader_hash && job.u.idvs.td_hash == other_job.u.idvs.td_hash) {
        other_job.u.idvs.total_num_jobs++;
        other_job.u.idvs.total_triangle_count += job.u.idvs.total_triangle_count;
        return true;
      } else if (job.opcode == CsfOpCode::RUN_COMPUTE &&
                 job.u.compute.shader_hash == other_job.u.compute.shader_hash &&
                 job.u.compute.job_size_x == other_job.u.compute.job_size_x &&
                 job.u.compute.job_size_y == other_job.u.compute.job_size_y &&
                 job.u.compute.job_size_z == other_job.u.compute.job_size_z &&
                 job.u.compute.wg_size_x == other_job.u.compute.wg_size_x &&
                 job.u.compute.wg_size_y == other_job.u.compute.wg_size_y &&
                 job.u.compute.wg_size_z == other_job.u.compute.wg_size_z &&
                 job.u.compute.can_merge_wg == other_job.u.compute.can_merge_wg &&
                 job.u.compute.task_increment == other_job.u.compute.task_increment &&
                 job.u.compute.task_axis == other_job.u.compute.task_axis) {
        other_job.u.compute.total_num_jobs++;
        return true;
      }
    }
  }

  return false;
}

void CsfStreamTracker::InsertGpuJobSlice(PerCsgData& csg_data, const GpuJob& job, int64_t end_ts) {
  int64_t duration = end_ts - job.start_ts;
  uint8_t depth;

  if (duration <= 0) {
    return;
  }

  for (depth = 0; depth < MAX_ASYNC_DEPTH; depth++) {
    if (csg_data.prev_job_ts_end[depth] < job.start_ts) {
      break;
    }
  }

  if (depth == MAX_ASYNC_DEPTH) {
    // skip
    return;
  }

  std::string slice_name = GetGpuJobDisplayName(job);

  TrackId track_id = csg_data.job_track_ids[depth];
  StringId title_id = context_->storage->InternString(slice_name.c_str());

  tables::SliceTable::Row row(job.start_ts, duration, track_id, kNullStringId, title_id);
  SliceId slice_id = context_->storage->mutable_slice_table()->Insert(row).id;

  csg_data.prev_job_ts_end[depth] = end_ts;

  if (job.opcode == CsfOpCode::RUN_IDVS) {
    TrackWriteTile(csg_data, job.u.idvs.td_hash, slice_id, end_ts);
  } else if (job.opcode == CsfOpCode::RUN_FULLSCREEN) {
    TrackWriteTile(csg_data, job.u.fullscreen.td_hash, slice_id, end_ts);
  } else if (job.opcode == CsfOpCode::RUN_FRAGMENT && job.u.fragment.td_hash != 0) { // skip hash 0, usually a pilot shader
    for (const auto& origin : csg_data.tile_writers[job.u.fragment.td_hash]) {
      context_->flow_tracker->InsertFlow(origin.slice_id, slice_id);
    }

    csg_data.tile_writers[job.u.fragment.td_hash].clear();
  }
}

void CsfStreamTracker::ClearSbMask(PerCsgData& csg_data, uint32_t csi, uint16_t sb_mask, int64_t ts) {
  auto& jobs = csg_data.active_gpu_jobs;

  for (auto it = jobs.begin(); it != jobs.end();) {
    if (it->csi == csi && it->start_ts < ts) {
      it->sb_mask &= ~sb_mask;
      if (it->sb_mask == 0) {
        InsertGpuJobSlice(csg_data, *it, ts);
        it = jobs.erase(it);
        continue;
      }
    }

    ++it;
  }
}

void CsfStreamTracker::InsertCsfInstruction(PerCsgData& csg_data, uint32_t csi, const CsfInstruction& instr) {
  TerminateCurrentCsfInstruction(csg_data, csi, instr.ts);
  csg_data.active_stream_events[csi] = instr;
}

void CsfStreamTracker::TerminateCurrentCsfInstruction(PerCsgData& csg_data, uint32_t csi, int64_t ts) {
  if (!csg_data.active_stream_events[csi].has_value()) {
    return;
  }

  auto instr = *csg_data.active_stream_events[csi];

  if (instr.opcode == CsfOpCode::TRACE_WAIT || instr.opcode == CsfOpCode::TRACE_SHARED_SB_INC) {
    uint16_t sb_mask = static_cast<uint16_t>((instr.instr_data >> 16) & 0xFFFF);
    bool indirect = ((instr.instr_data >> 52) & 0x1) != 0;

    if (indirect) {
      csg_data.active_indirect_sb_incs.push_back(std::make_pair(instr, csi));
    } else {
      ClearSbMask(csg_data, csi, sb_mask, ts);
    }
  } else if (instr.opcode == CsfOpCode::TRACE_SHARED_SB_DEC) {
    OnSharedSbDecFinished(csg_data, instr, ts);
  }

  int64_t duration = ts - instr.ts;
  duration = std::min(duration, GetMaxDuration(instr.opcode, instr.instr_data));
  if (instr.opcode == CsfOpCode::SYNC_SET32 || instr.opcode == CsfOpCode::SYNC_SET64 ||
      instr.opcode == CsfOpCode::SYNC_ADD32 || instr.opcode == CsfOpCode::SYNC_ADD64 ||
      instr.opcode == CsfOpCode::SYNC_WAIT32 || instr.opcode == CsfOpCode::SYNC_WAIT64) {
    if (instr.ts + duration > instr.u.sync_op.max_lifetime) {
      duration = instr.u.sync_op.max_lifetime - instr.ts;
    }
  }
  StringId title_id = context_->storage->InternString(instr.display_name.c_str());

  tables::SliceTable::Row row(instr.ts, duration, csg_data.csi_track_ids[csi], kNullStringId, title_id);
  SliceId slice_id = context_->storage->mutable_slice_table()->Insert(row).id;

  csg_data.active_stream_events[csi] = std::nullopt;

  if (instr.opcode == CsfOpCode::SYNC_SET32 || instr.opcode == CsfOpCode::SYNC_SET64 ||
      instr.opcode == CsfOpCode::SYNC_ADD32 || instr.opcode == CsfOpCode::SYNC_ADD64) {
    TrackSyncSet(instr.u.sync_op.addr, slice_id, instr.ts);
  } else if (instr.opcode == CsfOpCode::SYNC_WAIT32 || instr.opcode == CsfOpCode::SYNC_WAIT64) {
    TrackSyncWait(instr.u.sync_op.addr, slice_id, ts);
  }
}

void CsfStreamTracker::InsertKcpuInstruction(PerProcessData& process_data, uint32_t queue_id, const KcpuInstruction& instr) {
  TerminateCurrentKcpuInstruction(process_data, queue_id, instr.ts);
  process_data.active_kcpu_events[queue_id] = instr;
}

void CsfStreamTracker::TerminateCurrentKcpuInstruction(PerProcessData& process_data, uint32_t queue_id, int64_t ts) {
  if (!process_data.active_kcpu_events[queue_id].has_value()) {
    return;
  }

  auto instr = *process_data.active_kcpu_events[queue_id];

  int64_t duration = ts - instr.ts;
  duration = std::min(duration, GetMaxDuration(instr.opcode));
  StringId title_id = context_->storage->InternString(instr.display_name.c_str());

  tables::SliceTable::Row row(instr.ts, duration, process_data.kcpu_track_ids[queue_id], kNullStringId, title_id);
  SliceId slice_id = context_->storage->mutable_slice_table()->Insert(row).id;

  if (instr.opcode == KcpuOpcode::SYNC_SET) {
    TrackSyncSet(instr.u.sync_op.addr, slice_id, instr.ts);
  } else if (instr.opcode == KcpuOpcode::SYNC_WAIT) {
    TrackSyncWait(instr.u.sync_op.addr, slice_id, ts);
  }

  process_data.active_kcpu_events[queue_id] = std::nullopt;
}

void CsfStreamTracker::InsertCpuInstruction(CpuQueueData& queue_data, const CpuInstruction& instr) {
  TerminateCurrentCpuInstruction(queue_data, instr.ts);
  queue_data.active_event = instr;
}

void CsfStreamTracker::TerminateCurrentCpuInstruction(CpuQueueData& queue_data, int64_t ts) {
  if (!queue_data.active_event.has_value()) {
    return;
  }

  auto instr = *queue_data.active_event;

  int64_t duration = ts - instr.ts;
  duration = std::min(duration, GetMaxDuration(instr.opcode));
  StringId title_id = context_->storage->InternString(instr.display_name.c_str());

  tables::SliceTable::Row row(instr.ts, duration, queue_data.track_id, kNullStringId, title_id);
  SliceId slice_id = context_->storage->mutable_slice_table()->Insert(row).id;

  if (instr.opcode == CpuOpcode::SYNC_SET) {
    TrackSyncSet(instr.u.sync_op.addr, slice_id, instr.ts);
  } else if (instr.opcode == CpuOpcode::SYNC_WAIT) {
    TrackSyncWait(instr.u.sync_op.addr, slice_id, ts);
  }

  queue_data.active_event = std::nullopt;
}

void CsfStreamTracker::OnSharedSbDecFinished(PerCsgData& csg_data, const CsfInstruction& instr, int64_t ts) {
  // If a shared SB decrement finished, it implies that shared SB incs for the same SB entry also finished
  uint16_t sb_entry = static_cast<uint16_t>((instr.instr_data >> 48) & 0xF);

  for (size_t other_csi = 0; other_csi < NUM_CSIS; other_csi++) {
    if (!csg_data.active_stream_events[other_csi].has_value()) {
      continue;
    }

    auto other_instr = *csg_data.active_stream_events[other_csi];
    if (other_instr.opcode != CsfOpCode::TRACE_SHARED_SB_INC) {
      continue;
    }

    uint16_t other_sb_entry = static_cast<uint16_t>((other_instr.instr_data >> 48) & 0xF);
    bool other_indirect = ((other_instr.instr_data >> 52) & 0x1) != 0;
    if (other_sb_entry == sb_entry && !other_indirect) {
      TerminateCurrentCsfInstruction(csg_data, other_csi, ts);
    }
  }

  auto it = csg_data.active_indirect_sb_incs.begin();
  while (it != csg_data.active_indirect_sb_incs.end()) {
    uint16_t other_sb_entry = static_cast<uint16_t>((it->first.instr_data >> 48) & 0xF);

    if (other_sb_entry == sb_entry) {
      uint16_t sb_mask = static_cast<uint16_t>((it->first.instr_data >> 16) & 0xFFFF);
      ClearSbMask(csg_data, it->second, sb_mask, ts);
      it = csg_data.active_indirect_sb_incs.erase(it);
    } else {
      ++it;
    }
  }
}

void CsfStreamTracker::TerminateActiveSyncInstructions(uint64_t addr, int64_t ts, bool sets, bool waits) {
  // Sync addresses are global so we need to check all processes.
  for (auto& kv : process_data_) {
    for (auto& csg : kv.second->csg_data) {
      for (size_t csi = 0; csi < csg.second->active_stream_events.size(); csi++) {
        auto& csf_event = csg.second->active_stream_events[csi];
        if (!csf_event.has_value()) {
          continue;
        }

        if (sets) {
          if (csf_event->opcode == CsfOpCode::SYNC_ADD32 || csf_event->opcode == CsfOpCode::SYNC_ADD64 ||
              csf_event->opcode == CsfOpCode::SYNC_SET32 || csf_event->opcode == CsfOpCode::SYNC_SET64) {
            if (csf_event->u.sync_op.addr == addr) {
              // We cannot terminate the instruction directly since a GPU event can arrive later but still
              // have an earlier timestamp.
              csf_event->u.sync_op.max_lifetime = ts;
              continue;
            }
          }
        }

        if (waits) {
          if (csf_event->opcode == CsfOpCode::SYNC_WAIT32 || csf_event->opcode == CsfOpCode::SYNC_WAIT64) {
            if (csf_event->u.sync_op.addr == addr) {
              csf_event->u.sync_op.max_lifetime = ts;
              continue;
            }
          }
        }
      }
    }

    for (size_t queue_id = 0; queue_id < kv.second->active_kcpu_events.size(); queue_id++) {
      auto& kcpu_event = kv.second->active_kcpu_events[queue_id];
      if (!kcpu_event.has_value()) {
        continue;
      }

      if (sets && kcpu_event->opcode == KcpuOpcode::SYNC_SET && kcpu_event->u.sync_op.addr == addr) {
        TerminateCurrentKcpuInstruction(*(kv.second), queue_id, ts);
        continue;
      }

      if (waits && kcpu_event->opcode == KcpuOpcode::SYNC_WAIT && kcpu_event->u.sync_op.addr == addr) {
        TerminateCurrentKcpuInstruction(*(kv.second), queue_id, ts);
        continue;
      }
    }
  }

  for (auto& kv : cpu_queue_data_) {
    auto& cpu_event = kv.second->active_event;
    if (!cpu_event.has_value()) {
      continue;
    }

    if (sets && cpu_event->opcode == CpuOpcode::SYNC_SET && cpu_event->u.sync_op.addr == addr) {
      TerminateCurrentCpuInstruction(*(kv.second), ts);
      continue;
    }

    if (waits && cpu_event->opcode == CpuOpcode::SYNC_WAIT && cpu_event->u.sync_op.addr == addr) {
      TerminateCurrentCpuInstruction(*(kv.second), ts);
      continue;
    }
  }
}

static bool InSameInterval(int64_t a, int64_t b, const std::vector<int64_t>& points) {
  return std::lower_bound(points.begin(), points.end(), a) == std::lower_bound(points.begin(), points.end(), b);
}

void CsfStreamTracker::TrackSyncWait(uint64_t addr, SliceId slice_id, int64_t end_ts) {
  // We assume that when a SYNC_WAIT finishes, all SYNC_SETs that target that address
  // has also finished. This is not necessarily true since SYNC_WAITs can have different
  // thresholds, but the driver currently does not emit any such SYNC_WAITs.
  TerminateActiveSyncInstructions(addr, end_ts, true, false);

  SyncObjectSlice slice{end_ts, slice_id};
  sync_data_.waits[addr].push_back(slice);

  for (const auto& set : sync_data_.sets[addr]) {
    if (set.ts <= end_ts && InSameInterval(set.ts, end_ts, sync_data_.inits[addr])) {
      context_->flow_tracker->InsertFlow(set.slice_id, slice_id);
    }
  }
}

void CsfStreamTracker::TrackSyncSet(uint64_t addr, SliceId slice_id, int64_t start_ts) {
  SyncObjectSlice slice{start_ts, slice_id};
  sync_data_.sets[addr].push_back(slice);

  for (const auto& wait : sync_data_.waits[addr]) {
    if (start_ts <= wait.ts && InSameInterval(wait.ts, start_ts, sync_data_.inits[addr])) {
      context_->flow_tracker->InsertFlow(slice_id, wait.slice_id);
    }
  }
}

void CsfStreamTracker::TrackWriteTile(PerCsgData& csg_data, uint64_t addr, SliceId slice_id, int64_t ts) {
  TileHeapWriter writer{ts, slice_id};
  csg_data.tile_writers[addr].push_back(writer);
}

void CsfStreamTracker::ParseUmdEvent(int64_t ts, uint32_t pid, base::StringView event_data) {
  (void)ts;
  (void)pid;
  (void)event_data;

  // Strip trailing \n and \0. StringViews are not null-terminated, but the
  // writer could have appended a stray \0 depending on where the trace comes
  // from.
  size_t len = event_data.size();
  for (; len > 0; --len) {
    char last_char = event_data.at(len - 1);
    if (last_char != '\n' && last_char != '\0')
      break;
  }
  base::StringView str = event_data.substr(0, len);

  size_t off = 0;

  // This function reads the next field up to the next '|', '\0' or end(). It
  // advances |off| as it goes through fields.
  auto read_next_field = [&off, &str, len]() {
    for (size_t field_start = off;; ++off) {
      char c = off >= len ? '\0' : str.at(off);
      if (c == '|' || c == '\0') {
        auto res = str.substr(field_start, off - field_start);
        ++off;  // Eat the separator.
        return res;
      }
    }
  };

  // Ignore prefix 'M'
  read_next_field();

  auto event_name = read_next_field();

  if (event_name == "sync_wait") {
    CpuInstruction instr;
    instr.ts = ts;

    auto addr_s = read_next_field();
    auto addr = base::StringToUInt64(addr_s.ToStdString()).value_or(0);

    instr.opcode = CpuOpcode::SYNC_WAIT;
    instr.display_name = "SYNC_WAIT " + addr_s.ToStdString();
    instr.u.sync_op.addr = addr;

    auto& queue_data = GetCpuQueueData(GetUTid(static_cast<int32_t>(pid)));
    InsertCpuInstruction(queue_data, instr);
  } else if (event_name == "sync_set") {
    CpuInstruction instr;
    instr.ts = ts;

    auto addr_s = read_next_field();
    auto addr = base::StringToUInt64(addr_s.ToStdString()).value_or(0);

    instr.opcode = CpuOpcode::SYNC_SET;
    instr.display_name = "SYNC_SET " + addr_s.ToStdString();
    instr.u.sync_op.addr = addr;

    auto& queue_data = GetCpuQueueData(GetUTid(static_cast<int32_t>(pid)));
    InsertCpuInstruction(queue_data, instr);
  } else if (event_name == "sync_init") {
    auto addr_s = read_next_field();
    auto addr = base::StringToUInt64(addr_s.ToStdString()).value_or(0);

    sync_data_.inits[addr].push_back(ts);
    TerminateActiveSyncInstructions(addr, ts, true, true);
  } else if (event_name == "sync_wait_done") {
    TerminateCurrentCpuInstruction(GetCpuQueueData(GetUTid(static_cast<int32_t>(pid))), ts);
  } else {
    return;
  }
}

void CsfStreamTracker::ParseCsfEvent(int64_t ts, uint32_t field_id, protozero::ConstBytes blob) {
  using protos::pbzero::FtraceEvent;

  switch (field_id) {
    case FtraceEvent::kMaliCsfGoogleCacheFlushFieldNumber: {
      HandleCacheFlush(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleCshwifEventFieldNumber: {
      HandleCshwifEvent(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleEmulatedInstructionFieldNumber: {
      HandleEmulatedInstruction(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleIteratorEventFieldNumber: {
      HandleIteratorEvent(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleKcpuFenceSetFieldNumber: {
      HandleKcpuFenceSet(blob, ts);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleKcpuFenceWaitFieldNumber: {
      HandleKcpuFenceWait(blob, ts);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleKcpuSyncSetFieldNumber: {
      HandleKcpuSyncSet(blob, ts);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleKcpuSyncWaitFieldNumber: {
      HandleKcpuSyncWait(blob, ts);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleRunComputeFieldNumber: {
      HandleRunCompute(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleRunFragmentFieldNumber: {
      HandleRunFragment(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleRunFullscreenFieldNumber: {
      HandleRunFullscreen(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleRunIdvsFieldNumber: {
      HandleRunIdvs(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleScoreboardZeroFieldNumber: {
      HandleScoreboardZero(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleSyncSetFieldNumber: {
      HandleSyncSet(blob);
      break;
    }
    case FtraceEvent::kMaliCsfGoogleSyncWaitFieldNumber: {
      HandleSyncWait(blob);
      break;
    }
    default: break;
  }
}

void CsfStreamTracker::HandleCacheFlush(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleCacheFlushFtraceEvent::Decoder evt(blob.data,
                                                                  blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  GpuJob job = {};

  job.opcode = CsfOpCode::FLUSH_CACHE2;
  job.csi = evt.csi();
  job.start_ts = ts;
  job.sb_mask = static_cast<uint16_t>(1 << evt.sb_entry());

  job.u.flush_cache.l2_mode = static_cast<int>(evt.l2_mode());
  job.u.flush_cache.lsc_mode = static_cast<int>(evt.lsc_mode());
  job.u.flush_cache.other_mode = static_cast<int>(evt.other_mode());

  InsertGpuJob(csg_data, job);
}

void CsfStreamTracker::HandleCshwifEvent(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleCshwifEventFtraceEvent::Decoder evt(blob.data,
                                                                   blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto& data = GetCshwifData(evt.index());

  if (data.current_data.has_value()) {
    StringId title_id = context_->storage->InternString(data.current_data->c_str());
    int64_t duration = ts - *data.current_start_time;

    tables::SliceTable::Row row(*data.current_start_time, duration, data.track_id, kNullStringId, title_id);
    context_->storage->mutable_slice_table()->Insert(row);

    data.current_data = std::nullopt;
    data.current_start_time = std::nullopt;
  }

  data.current_data = GetCshwifName(evt.pid(), evt.csi(), evt.csg(), evt.kctx_id(), evt.state());
  data.current_start_time = ts;
}

void CsfStreamTracker::HandleEmulatedInstruction(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleEmulatedInstructionFtraceEvent::Decoder evt(blob.data,
                                                                           blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  auto display_name = GetInstrDisplayName(evt.instr());

  if (!display_name.has_value()) {
    TerminateCurrentCsfInstruction(csg_data, evt.csi(), ts);
    return;
  }

  CsfInstruction instr = {};
  instr.opcode = static_cast<CsfOpCode>(evt.instr() >> 56);
  instr.instr_data = evt.instr();
  instr.ts = ts;
  instr.display_name = *display_name;

  InsertCsfInstruction(csg_data, evt.csi(), instr);
}

void CsfStreamTracker::HandleIteratorEvent(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleIteratorEventFtraceEvent::Decoder evt(blob.data,
                                                                     blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto& data = GetIteratorData(evt.type(), evt.index());

  if (data.current_data.has_value()) {
    StringId title_id = context_->storage->InternString(data.current_data->c_str());
    int64_t duration = ts - *data.current_start_time;

    tables::SliceTable::Row row(*data.current_start_time, duration, data.track_id, kNullStringId, title_id);
    context_->storage->mutable_slice_table()->Insert(row);

    data.current_data = std::nullopt;
    data.current_start_time = std::nullopt;
  }

  data.current_data = GetIteratorStateName(evt.pid(), evt.csg(), evt.kctx_id(), evt.state());
  data.current_start_time = ts;
}

void CsfStreamTracker::HandleRunCompute(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleRunComputeFtraceEvent::Decoder evt(blob.data,
                                                                  blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());
  GpuJob job = {};

  job.opcode = CsfOpCode::RUN_COMPUTE;
  job.csi = evt.csi();
  job.start_ts = ts;
  job.sb_mask = static_cast<uint16_t>(1 << evt.sb_entry());

  job.u.compute.shader_hash = evt.shader_hash();

  uint32_t wg_size = evt.wg_size();
  job.u.compute.wg_size_x = static_cast<int>(wg_size & 0x3FF);
  job.u.compute.wg_size_y = static_cast<int>((wg_size >> 10) & 0x3FF);
  job.u.compute.wg_size_z = static_cast<int>((wg_size >> 20) & 0x3FF);
  job.u.compute.can_merge_wg = static_cast<int>((wg_size >> 31) != 0);

  job.u.compute.job_size_x = static_cast<int>(evt.job_size_x());
  job.u.compute.job_size_y = static_cast<int>(evt.job_size_y());
  job.u.compute.job_size_z = static_cast<int>(evt.job_size_z());

  uint32_t task_incr = evt.task_increment_and_axis();
  job.u.compute.task_increment = static_cast<int>(task_incr & 0x3FFF);
  job.u.compute.task_axis = static_cast<int>((task_incr >> 14) & 0x3);

  job.u.compute.total_num_jobs = 1;

  InsertGpuJob(csg_data, job);

  CsfInstruction instr = {};
  instr.opcode = job.opcode;
  instr.ts = ts;
  instr.display_name = GetGpuJobDisplayName(job);

  InsertCsfInstruction(csg_data, evt.csi(), instr);
}

void CsfStreamTracker::HandleRunFragment(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleRunFragmentFtraceEvent::Decoder evt(blob.data,
                                                                   blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  GpuJob job = {};

  job.opcode = CsfOpCode::RUN_FRAGMENT;
  job.csi = evt.csi();
  job.start_ts = ts;
  job.sb_mask = static_cast<uint16_t>(1 << evt.sb_entry());

  job.u.fragment.width = static_cast<int>(evt.width());
  job.u.fragment.height = static_cast<int>(evt.height());
  job.u.fragment.td_hash = evt.td_hash();

  InsertGpuJob(csg_data, job);

  CsfInstruction instr = {};
  instr.opcode = job.opcode;
  instr.ts = ts;
  instr.display_name = GetGpuJobDisplayName(job);

  InsertCsfInstruction(csg_data, evt.csi(), instr);
}

void CsfStreamTracker::HandleRunFullscreen(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleRunFullscreenFtraceEvent::Decoder evt(blob.data,
                                                                     blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  GpuJob job = {};

  job.opcode = CsfOpCode::RUN_FULLSCREEN;
  job.csi = evt.csi();
  job.start_ts = ts;
  job.sb_mask = static_cast<uint16_t>(1 << evt.sb_entry());

  job.u.fullscreen.shader_hash = evt.shader_hash();
  job.u.fullscreen.td_hash = evt.td_hash();

  InsertGpuJob(csg_data, job);

  CsfInstruction instr = {};
  instr.opcode = job.opcode;
  instr.ts = ts;
  instr.display_name = GetGpuJobDisplayName(job);

  InsertCsfInstruction(csg_data, evt.csi(), instr);
}

void CsfStreamTracker::HandleRunIdvs(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleRunIdvsFtraceEvent::Decoder evt(blob.data,
                                                               blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  GpuJob job = {};

  job.opcode = CsfOpCode::RUN_IDVS;
  job.csi = evt.csi();
  job.start_ts = ts;
  job.sb_mask = static_cast<uint16_t>(1 << evt.sb_entry());

  job.u.idvs.shader_hash = evt.shader_hash();
  job.u.idvs.td_hash = evt.td_hash();
  job.u.idvs.total_triangle_count = evt.triangle_count();
  job.u.idvs.total_num_jobs = 1;

  InsertGpuJob(csg_data, job);

  CsfInstruction instr = {};
  instr.opcode = job.opcode;
  instr.ts = ts;
  instr.display_name = GetGpuJobDisplayName(job);

  InsertCsfInstruction(csg_data, evt.csi(), instr);
}

void CsfStreamTracker::HandleScoreboardZero(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleScoreboardZeroFtraceEvent::Decoder evt(blob.data,
                                                                      blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  ClearSbMask(csg_data, evt.csi(), static_cast<uint16_t>(evt.sb_mask()), ts);
}

void CsfStreamTracker::HandleSyncSet(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleSyncSetFtraceEvent::Decoder evt(blob.data,
                                                               blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  CsfInstruction instr = {};
  instr.opcode = CsfOpCode::SYNC_SET32;
  instr.ts = ts;
  instr.display_name = "SYNC_SET " + std::to_string(evt.cqs_addr());
  instr.u.sync_op.addr = evt.cqs_addr();
  instr.u.sync_op.max_lifetime = std::numeric_limits<int64_t>::max();

  InsertCsfInstruction(csg_data, evt.csi(), instr);
}

void CsfStreamTracker::HandleSyncWait(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfGoogleSyncWaitFtraceEvent::Decoder evt(blob.data,
                                                                blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());
  auto pid = GetUPid(evt.pid());
  auto& csg_data = GetCsgData(pid, evt.kctx_id(), evt.csg());

  CsfInstruction instr = {};
  instr.opcode = CsfOpCode::SYNC_WAIT32;
  instr.ts = ts;
  instr.display_name = "SYNC_WAIT " + std::to_string(evt.cqs_addr());
  instr.u.sync_op.addr = evt.cqs_addr();
  instr.u.sync_op.max_lifetime = std::numeric_limits<int64_t>::max();

  for (const auto& wait : sync_data_.waits[instr.u.sync_op.addr]) {
    if (ts <= wait.ts && InSameInterval(ts, wait.ts, sync_data_.inits[instr.u.sync_op.addr])) {
      instr.u.sync_op.max_lifetime = std::min(instr.u.sync_op.max_lifetime, wait.ts);
    }
  }

  InsertCsfInstruction(csg_data, evt.csi(), instr);
}

void CsfStreamTracker::HandleKcpuFenceSet(protozero::ConstBytes blob, int64_t ts) {
  protos::pbzero::MaliCsfGoogleKcpuFenceSetFtraceEvent::Decoder evt(blob.data,
                                                                    blob.size);
  auto pid = GetUPid(evt.pid());
  auto& process_data = GetProcessData(pid, evt.kctx_id());

  KcpuInstruction instr = {};
  instr.opcode = KcpuOpcode::FENCE_SET;
  instr.ts = ts;
  instr.display_name = "FENCE_SET";

  InsertKcpuInstruction(process_data, 0, instr);
}

void CsfStreamTracker::HandleKcpuFenceWait(protozero::ConstBytes blob, int64_t ts) {
  protos::pbzero::MaliCsfGoogleKcpuFenceWaitFtraceEvent::Decoder evt(blob.data,
                                                                     blob.size);
  auto pid = GetUPid(evt.pid());
  auto& process_data = GetProcessData(pid, evt.kctx_id());

  KcpuInstruction instr = {};
  instr.opcode = KcpuOpcode::FENCE_WAIT;
  instr.ts = ts;
  instr.display_name = "FENCE_WAIT";

  InsertKcpuInstruction(process_data, 0, instr);
}

void CsfStreamTracker::HandleKcpuSyncSet(protozero::ConstBytes blob, int64_t ts) {
  protos::pbzero::MaliCsfGoogleKcpuSyncSetFtraceEvent::Decoder evt(blob.data,
                                                                   blob.size);
  auto pid = GetUPid(evt.pid());
  auto& process_data = GetProcessData(pid, evt.kctx_id());

  KcpuInstruction instr = {};
  instr.opcode = KcpuOpcode::SYNC_SET;
  instr.ts = ts;
  instr.display_name = "SYNC_SET " + std::to_string(evt.cqs_addr());
  instr.u.sync_op.addr = evt.cqs_addr();

  InsertKcpuInstruction(process_data, evt.queue_id() * 0, instr);
}

void CsfStreamTracker::HandleKcpuSyncWait(protozero::ConstBytes blob, int64_t ts) {
  protos::pbzero::MaliCsfGoogleKcpuSyncWaitFtraceEvent::Decoder evt(blob.data,
                                                                    blob.size);
  auto pid = GetUPid(evt.pid());
  auto& process_data = GetProcessData(pid, evt.kctx_id());

  KcpuInstruction instr = {};
  instr.opcode = KcpuOpcode::SYNC_WAIT;
  instr.ts = ts;
  instr.display_name = "SYNC_WAIT " + std::to_string(evt.cqs_addr());
  instr.u.sync_op.addr = evt.cqs_addr();

  InsertKcpuInstruction(process_data, evt.queue_id() * 0, instr);
}

CsfStreamTracker::CshwifData& CsfStreamTracker::GetCshwifData(uint64_t index) {
  static constexpr auto kCshwifBlueprint =
    tracks::SliceBlueprint("mali_cswhif_state",
                           tracks::DimensionBlueprints(
                               tracks::StringDimensionBlueprint("cshwif_name")
                           ),
                           tracks::DynamicNameBlueprint());

  auto it = cshwif_data_.find(index);
  if (it != cshwif_data_.end()) {
    return *it->second;
  }

  base::StackString<32> name("CSWHIF %d", (int)index);
  auto name_id = context_->storage->InternString(name.c_str());
  TrackId track_id = context_->track_tracker->InternTrack(kCshwifBlueprint, tracks::Dimensions(name.string_view()), tracks::DynamicName(name_id));

  cshwif_data_[index] = std::make_unique<CshwifData>(CshwifData{track_id, std::nullopt, std::nullopt});
  return *cshwif_data_[index];
}

CsfStreamTracker::IteratorData& CsfStreamTracker::GetIteratorData(uint32_t type, uint32_t index) {
  static constexpr auto kIteratorBlueprint =
    tracks::SliceBlueprint("mali_iterator_state",
                           tracks::DimensionBlueprints(
                               tracks::StringDimensionBlueprint("iterator_name")
                           ),
                           tracks::DynamicNameBlueprint());
  uint64_t key = (static_cast<uint64_t>(type) << 32) | index;
  auto it = iterator_data_.find(key);
  if (it != iterator_data_.end()) {
    return *it->second;
  }

  base::StackString<32> name("%s %d", IteratorName(type), index);
  auto name_id = context_->storage->InternString(name.c_str());
  TrackId track_id = context_->track_tracker->InternTrack(kIteratorBlueprint, tracks::Dimensions(name.string_view()), tracks::DynamicName(name_id));

  iterator_data_[key] = std::make_unique<IteratorData>(IteratorData{track_id, std::nullopt, std::nullopt});
  return *iterator_data_[key];
}

void CsfStreamTracker::InitInternalShaderTable() {
  internal_shader_table_ = {
    { 0x65776b4c, "BEGIN_SUBPASS_DEFAULT" },
    { 0x69426d66, "BLIT_IMAGE_COLOR_T2D_INONE_ONONE" },
    { 0x56455869, "BLIT_IMAGE_COLOR_T2D_INONE_ONONE_HIGHP" },
    { 0x59486457, "BLIT_IMAGE_COLOR_T2D_INONE_OSINT" },
    { 0x6c376937, "BLIT_IMAGE_COLOR_T2D_INONE_OSINT_HIGHP" },
    { 0x65574c73, "BLIT_IMAGE_COLOR_T2D_INONE_OUINT" },
    { 0x4e6d2b5a, "BLIT_IMAGE_COLOR_T2D_INONE_OUINT_HIGHP" },
    { 0x4f2f702b, "BLIT_IMAGE_COLOR_T2D_ISINT_ONONE" },
    { 0x45363336, "BLIT_IMAGE_COLOR_T2D_ISINT_ONONE_HIGHP" },
    { 0x41715a6a, "BLIT_IMAGE_COLOR_T2D_ISINT_OSINT" },
    { 0x41727a7a, "BLIT_IMAGE_COLOR_T2D_ISINT_OSINT_HIGHP" },
    { 0x49565335, "BLIT_IMAGE_COLOR_T2D_ISINT_OUINT" },
    { 0x636b6732, "BLIT_IMAGE_COLOR_T2D_ISINT_OUINT_HIGHP" },
    { 0x455a776c, "BLIT_IMAGE_COLOR_T2D_IUINT_ONONE" },
    { 0x64477a4a, "BLIT_IMAGE_COLOR_T2D_IUINT_ONONE_HIGHP" },
    { 0x41715a6a, "BLIT_IMAGE_COLOR_T2D_IUINT_OSINT" },
    { 0x41727a7a, "BLIT_IMAGE_COLOR_T2D_IUINT_OSINT_HIGHP" },
    { 0x49565335, "BLIT_IMAGE_COLOR_T2D_IUINT_OUINT" },
    { 0x636b6732, "BLIT_IMAGE_COLOR_T2D_IUINT_OUINT_HIGHP" },
    { 0x71667044, "BLIT_IMAGE_COLOR_T3D_INONE_ONONE" },
    { 0x6a6a4e79, "BLIT_IMAGE_COLOR_T3D_INONE_ONONE_HIGHP" },
    { 0x4653466f, "BLIT_IMAGE_COLOR_T3D_INONE_OSINT" },
    { 0x4649366c, "BLIT_IMAGE_COLOR_T3D_INONE_OSINT_HIGHP" },
    { 0x4a426178, "BLIT_IMAGE_COLOR_T3D_INONE_OUINT" },
    { 0x44305455, "BLIT_IMAGE_COLOR_T3D_INONE_OUINT_HIGHP" },
    { 0x6c756645, "BLIT_IMAGE_COLOR_T3D_ISINT_ONONE" },
    { 0x4e4c514c, "BLIT_IMAGE_COLOR_T3D_ISINT_ONONE_HIGHP" },
    { 0x6b677935, "BLIT_IMAGE_COLOR_T3D_ISINT_OSINT" },
    { 0x48383245, "BLIT_IMAGE_COLOR_T3D_ISINT_OSINT_HIGHP" },
    { 0x5068772b, "BLIT_IMAGE_COLOR_T3D_ISINT_OUINT" },
    { 0x6f4a4736, "BLIT_IMAGE_COLOR_T3D_ISINT_OUINT_HIGHP" },
    { 0x736c3666, "BLIT_IMAGE_COLOR_T3D_IUINT_ONONE" },
    { 0x514a2b7a, "BLIT_IMAGE_COLOR_T3D_IUINT_ONONE_HIGHP" },
    { 0x6b677935, "BLIT_IMAGE_COLOR_T3D_IUINT_OSINT" },
    { 0x48383245, "BLIT_IMAGE_COLOR_T3D_IUINT_OSINT_HIGHP" },
    { 0x5068772b, "BLIT_IMAGE_COLOR_T3D_IUINT_OUINT" },
    { 0x6f4a4736, "BLIT_IMAGE_COLOR_T3D_IUINT_OUINT_HIGHP" },
    { 0x54707a77, "BLIT_IMAGE_COLOR_YUV_BT2020FULL" },
    { 0x70626835, "BLIT_IMAGE_COLOR_YUV_BT2020NARROW" },
    { 0x3555676e, "BLIT_IMAGE_COLOR_YUV_BT601FULL" },
    { 0x7139422b, "BLIT_IMAGE_COLOR_YUV_BT601NARROW" },
    { 0x6a514933, "BLIT_IMAGE_COLOR_YUV_BT709FULL" },
    { 0x384f6963, "BLIT_IMAGE_COLOR_YUV_BT709NARROW" },
    { 0x75794876, "BLIT_IMAGE_D24S8_T2D" },
    { 0x6c336343, "BLIT_IMAGE_D24S8_T3D" },
    { 0x68483451, "BLIT_IMAGE_DEPTH_STENCIL_T2D" },
    { 0x6e357167, "BLIT_IMAGE_DEPTH_STENCIL_T3D" },
    { 0x5157646f, "BLIT_IMAGE_DEPTH_T2D" },
    { 0x494e4a66, "BLIT_IMAGE_DEPTH_T3D" },
    { 0x62393062, "BLIT_IMAGE_STENCIL_T2D" },
    { 0x526c3262, "BLIT_IMAGE_STENCIL_T3D" },
    { 0x3932716b, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_00_INIT_LOOKUP_DEFAULT" },
    { 0x7767315a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_01_PREPROCESS_GEO_CGEO" },
    { 0x36666445, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_01_PREPROCESS_GEO_INST" },
    { 0x64366236, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_01_PREPROCESS_GEO_TRIS" },
    { 0x7361475a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_02_PREPROCESS_PRI_CGEO" },
    { 0x766f3078, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_02_PREPROCESS_PRI_INST" },
    { 0x4657625a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_02_PREPROCESS_PRI_TRIS" },
    { 0x7361475a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_02_PREPROCESS_PRI_V0_CGEO" },
    { 0x35482f4c, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_02_PREPROCESS_PRI_V0_INST" },
    { 0x4657625a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_02_PREPROCESS_PRI_V0_TRIS" },
    { 0x4331526d, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_03_PREPROCESS_REMOVE_INACTIVES_DEFAULT" },
    { 0x76594a64, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_04_RANGE_BOUNDS_DEFAULT" },
    { 0x78444b5a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_05_RANGE_BOUNDS_REDUCTION_DEFAULT" },
    { 0x4d423467, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_06_INIT_PARTITIONS_DEFAULT" },
    { 0x62334d62, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_07_SCHEDULE_PARTITION_WORK_DEFAULT" },
    { 0x646f3477, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_08_SCHEDULE_PARTITION_WORK_INDICES_DEFAULT" },
    { 0x57546941, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_09_PARTITION_PRIMITIVES_DEFAULT" },
    { 0x346a5375, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_10_COMPUTE_COST_DEFAULT" },
    { 0x77365339, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_11_BEST_SPLIT_DEFAULT" },
    { 0x4c454731, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_12_SCHEDULE_WORK_DEFAULT" },
    { 0x3535796a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_13_SPLIT_GEOMETRY_DEFAULT" },
    { 0x46524964, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_0_CGEO" },
    { 0x43546832, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_0_INST" },
    { 0x5842646e, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_0_TRIS" },
    { 0x5075714a, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_1_CGEO" },
    { 0x70356159, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_1_INST" },
    { 0x48374341, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_1_TRIS" },
    { 0x66543266, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_1_V0_CGEO" },
    { 0x446c6e61, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_1_V0_INST" },
    { 0x75357835, "BUILD_ACCELERATION_STRUCTURE_SAH_STAGE_14_PACKING_1_V0_TRIS" },
    { 0x3932716b, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_0_DEFAULT" },
    { 0x5a765561, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_1_CGEO" },
    { 0x4c2b7263, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_1_INST" },
    { 0x33364c4d, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_1_TRIS" },
    { 0x75315a6d, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_2_CGEO" },
    { 0x522b4d79, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_2_INST" },
    { 0x76793471, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_2_TRIS" },
    { 0x75315a6d, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_2_V0_CGEO" },
    { 0x6f395478, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_2_V0_INST" },
    { 0x76793471, "BUILD_ACCELERATION_STRUCTURE_STAGE_0_PREPROCESS_2_V0_TRIS" },
    { 0x4e587244, "BUILD_ACCELERATION_STRUCTURE_STAGE_1_MORTON_DEFAULT" },
    { 0x376a5453, "BUILD_ACCELERATION_STRUCTURE_STAGE_2_RADIX_SORT_0_DEFAULT" },
    { 0x67765464, "BUILD_ACCELERATION_STRUCTURE_STAGE_2_RADIX_SORT_1_DEFAULT" },
    { 0x41506879, "BUILD_ACCELERATION_STRUCTURE_STAGE_2_RADIX_SORT_2_DEFAULT" },
    { 0x70656d53, "BUILD_ACCELERATION_STRUCTURE_STAGE_2_RADIX_SORT_3_DEFAULT" },
    { 0x34733649, "BUILD_ACCELERATION_STRUCTURE_STAGE_3_LBVH_DEFAULT" },
    { 0x57586274, "BUILD_ACCELERATION_STRUCTURE_STAGE_4_REFIT_DEFAULT" },
    { 0x38663038, "BUILD_ACCELERATION_STRUCTURE_STAGE_5_COMPACTION_ALLOC_DEFAULT" },
    { 0x4e55664e, "BUILD_ACCELERATION_STRUCTURE_STAGE_6_COMPACTION_ASSIGN_DEFAULT" },
    { 0x6c515544, "BUILD_ACCELERATION_STRUCTURE_STAGE_7_PACKING_CGEO" },
    { 0x70493265, "BUILD_ACCELERATION_STRUCTURE_STAGE_7_PACKING_INST" },
    { 0x72397a4e, "BUILD_ACCELERATION_STRUCTURE_STAGE_7_PACKING_TRIS" },
    { 0x4d415839, "BUILD_ACCELERATION_STRUCTURE_STAGE_7_PACKING_V0_CGEO" },
    { 0x4953386d, "BUILD_ACCELERATION_STRUCTURE_STAGE_7_PACKING_V0_INST" },
    { 0x77304f4c, "BUILD_ACCELERATION_STRUCTURE_STAGE_7_PACKING_V0_TRIS" },
    { 0x4473337a, "COMPUTE_PILOTS_DEFAULT" },
    { 0x4d4d3666, "COPY_ACCELERATION_STRUCTURE_DEFAULT" },
    { 0x4e64322f, "COPY_ACCELERATION_STRUCTURE_TO_MEMORY_DEFAULT" },
    { 0x3470516f, "COPY_ACCELERATION_STRUCTURE_TO_MEMORY_PREPARE_DEFAULT" },
    { 0x65427065, "COPY_ACCELERATION_STRUCTURE_TO_MEMORY_PREPARE_V0_DEFAULT" },
    { 0x6c6e6561, "COPY_ACCELERATION_STRUCTURE_TO_MEMORY_V0_DEFAULT" },
    { 0x504e7751, "COPY_BUFFER_DEFAULT" },
    { 0x2b36502f, "COPY_IMAGE_DEFAULT" },
    { 0x35312b67, "COPY_IMAGE_AFBC_TO_BC_DEFAULT" },
    { 0x6b63692f, "COPY_IMAGE_BC_TO_AFBC_DEFAULT" },
    { 0x7a365263, "COPY_IMAGE_DSTBLOCKSIZE1X1" },
    { 0x57614157, "COPY_IMAGE_DSTBLOCKSIZE4X4" },
    { 0x73303161, "COPY_IMAGE_SRCBLOCKSIZE1X1" },
    { 0x49595547, "COPY_IMAGE_SRCBLOCKSIZE1X1_DSTBLOCKSIZE1X1" },
    { 0x71653476, "COPY_IMAGE_SRCBLOCKSIZE1X1_DSTBLOCKSIZE4X4" },
    { 0x544b366c, "COPY_IMAGE_SRCBLOCKSIZE4X4" },
    { 0x397a505a, "COPY_IMAGE_SRCBLOCKSIZE4X4_DSTBLOCKSIZE1X1" },
    { 0x36745a61, "COPY_IMAGE_SRCBLOCKSIZE4X4_DSTBLOCKSIZE4X4" },
    { 0x4b376b76, "COPY_IMAGE_UNCOMPRESSED_DEFAULT" },
    { 0x49792f2f, "COPY_MEMORY_TO_ACCELERATION_STRUCTURE_DEFAULT" },
    { 0x73756d42, "COPY_MEMORY_TO_ACCELERATION_STRUCTURE_PREPARE_DEFAULT" },
    { 0x376f7037, "COPY_MEMORY_TO_ACCELERATION_STRUCTURE_PREPARE_V0_DEFAULT" },
    { 0x4d317a55, "COPY_MEMORY_TO_ACCELERATION_STRUCTURE_V0_DEFAULT" },
    { 0x5864706a, "COPY_QUERY_POOL_RESULTS_DEFAULT" },
    { 0x6f673177, "COPY_QUERY_POOL_RESULTS_XFB_DEFAULT" },
    { 0x38326c50, "CRC_FLAGS_PILOT_DEFAULT" },
    { 0x6e553478, "CRC_FLAGS_PILOT_DISABLECRCREAD" },
    { 0x42415461, "CRC_INIT_HYBRID_PILOT_DEFAULT" },
    { 0x38575574, "DISPATCH_INDIRECT_DEFAULT" },
    { 0x4158616d, "DRAWCALLS_MALLOC_IDVS_DEFAULT" },
    { 0x79624767, "DRAWCALLS_STREAM_DEFAULT" },
    { 0x65344c44, "DWB_SHADER_DEFAULT" },
    { 0x654b5277, "EXECUTE_SECONDARY_DEFAULT" },
    { 0x4657685a, "FILL_BUFFER_DEFAULT" },
    { 0x67474178, "FRAGMENT_PILOTS_DEFAULT" },
    { 0x69697849, "GENERATE_MIPMAP_DEFAULT" },
    { 0x4a372f6f, "GENERATE_MIPMAP_HIGHP" },
    { 0x72577a53, "GENERATE_MIPMAP_HODD" },
    { 0x71567149, "GENERATE_MIPMAP_HODD_HIGHP" },
    { 0x49537658, "GENERATE_MIPMAP_T3D" },
    { 0x2f766b53, "GENERATE_MIPMAP_T3D_HIGHP" },
    { 0x48306848, "GENERATE_MIPMAP_T3D_HODD" },
    { 0x6470706c, "GENERATE_MIPMAP_T3D_HODD_HIGHP" },
    { 0x72704444, "GENERATE_MIPMAP_T3D_WHODD" },
    { 0x6e4c6364, "GENERATE_MIPMAP_T3D_WHODD_HIGHP" },
    { 0x75645647, "GENERATE_MIPMAP_T3D_WODD" },
    { 0x4e414272, "GENERATE_MIPMAP_T3D_WODD_HIGHP" },
    { 0x6b723668, "GENERATE_MIPMAP_WHODD" },
    { 0x325a7972, "GENERATE_MIPMAP_WHODD_HIGHP" },
    { 0x4e775836, "GENERATE_MIPMAP_WODD" },
    { 0x7634642f, "GENERATE_MIPMAP_WODD_HIGHP" },
    { 0x45596367, "GEOM_ALLOCATOR_STREAM_DEFAULT" },
    { 0x79662f37, "GEOM_BLOCK_DEFAULT" },
    { 0x76727133, "GEOM_LAYER_DEFAULT" },
    { 0x5a2f326c, "GEOM_PASSTHROUGH_DEFAULT" },
    { 0x56337452, "GEOM_PASSTHROUGH_POS_ONLY_DEFAULT" },
    { 0x2f453167, "GEOM_REORDER_DEFAULT" },
    { 0x62624a36, "GEOM_SUM_DEFAULT" },
    { 0x4e635975, "IDVS_PASSTHROUGH_DEFAULT" },
    { 0x45334841, "IDVS_PASSTHROUGH_POS_ONLY_DEFAULT" },
    { 0x47725378, "IDVS_POSITION_VARIANT_DEFAULT" },
    { 0x54627571, "INDEX_SCAN_DEFAULT" },
    { 0x71505230, "MODIFY_DEPTH_DEFAULT" },
    { 0x76477675, "NOP_DEFAULT" },
    { 0x32774772, "PG_QUERY_DEFAULT" },
    { 0x7254316d, "PG_QUERY_PREPARE_STREAM_DEFAULT" },
    { 0x36355968, "PROCESS_FRAGMENT_DENSITY_MAP_SUBSAMPLEKEY" },
    { 0x7a546f67, "PROCESS_FRAGMENT_DENSITY_MAP_TEM0" },
    { 0x4b504858, "PROCESS_FRAGMENT_DENSITY_MAP_TEM1" },
    { 0x3975427a, "PROCESS_FRAGMENT_DENSITY_MAP_TEM2" },
    { 0x525a6e54, "READBACK_1X_UNRESOLVED_COLORCLEAR_MRT1_ONONE" },
    { 0x58522b6b, "READBACK_1X_UNRESOLVED_COLORCLEAR_MRT1_OSINT" },
    { 0x6142797a, "READBACK_1X_UNRESOLVED_COLORCLEAR_MRT1_OUINT" },
    { 0x664d4354, "READBACK_1X_UNRESOLVED_COLOR_MRT1_ONONE" },
    { 0x66346f37, "READBACK_1X_UNRESOLVED_COLOR_MRT1_OSINT" },
    { 0x625a3666, "READBACK_1X_UNRESOLVED_COLOR_MRT1_OUINT" },
    { 0x525a305a, "READBACK_1X_UNRESOLVED_DEPTH" },
    { 0x525a305a, "READBACK_1X_UNRESOLVED_DEPTH_D24" },
    { 0x7a343272, "READBACK_1X_UNRESOLVED_DEPTH_STENCIL" },
    { 0x787a734b, "READBACK_1X_UNRESOLVED_DEPTH_STENCIL_D24" },
    { 0x4f555252, "READBACK_1X_UNRESOLVED_OUTEREDGE_COLOR_MRT1_ONONE" },
    { 0x6b4d4645, "READBACK_1X_UNRESOLVED_OUTEREDGE_COLOR_MRT1_OSINT" },
    { 0x42584673, "READBACK_1X_UNRESOLVED_OUTEREDGE_COLOR_MRT1_OUINT" },
    { 0x74645756, "READBACK_1X_UNRESOLVED_OUTEREDGE_DEPTH" },
    { 0x682f7164, "READBACK_1X_UNRESOLVED_OUTEREDGE_DEPTH_STENCIL" },
    { 0x6b764642, "READBACK_1X_UNRESOLVED_OUTEREDGE_DEPTH_STENCIL_D24" },
    { 0x44597955, "READBACK_1X_UNRESOLVED_OUTEREDGE_STENCIL" },
    { 0x56324a75, "READBACK_1X_UNRESOLVED_STENCIL" },
    { 0x53576155, "TESS_PASS1_GEOMETRY_QUAD" },
    { 0x72394a32, "TESS_PASS1_GEOMETRY_TRIANGLE" },
    { 0x79563148, "TESS_PASS1_ISOLINE" },
    { 0x67374875, "TESS_PASS1_QUAD" },
    { 0x352f6b69, "TESS_PASS1_TRIANGLE" },
    { 0x43474449, "TESS_PASS2_ALLOCATOR_STREAM_DEFAULT" },
    { 0x2f696e45, "TESS_PASS2_ALLOCATOR_STREAM_GEOMETRY" },
    { 0x7278564e, "TESS_PASS2_BLOCK_DEFAULT" },
    { 0x542f4846, "TESS_PASS2_PATCH_DEFAULT" },
    { 0x7463744d, "TESS_PASS2_SUM_DEFAULT" },
    { 0x6e566e71, "TESS_PASS3_INDEX_GEOMETRY_QUAD_TRIANGLEOUT" },
    { 0x476b4854, "TESS_PASS3_INDEX_GEOMETRY_TRIANGLE_TRIANGLEOUT" },
    { 0x6b644c31, "TESS_PASS3_INDEX_ISOLINE" },
    { 0x46767144, "TESS_PASS3_INDEX_QUAD" },
    { 0x6b6b7a75, "TESS_PASS3_INDEX_QUAD_TRIANGLEOUT" },
    { 0x46767144, "TESS_PASS3_INDEX_TRIANGLE" },
    { 0x53693951, "TESS_PASS3_INDEX_TRIANGLE_TRIANGLEOUT" },
    { 0x76633034, "TESS_PASS3_POINT_ISOLINE" },
    { 0x38764f79, "TESS_PASS3_POINT_QUAD" },
    { 0x706c5a69, "TESS_PASS3_POINT_TRIANGLE" },
    { 0x594f5172, "TESS_PASS4_INDEX_DEFAULT" },
    { 0x5953494b, "TESS_PASS4_INDEX_GEOMETRY" },
    { 0x5853696a, "TESS_PASS4_POINT_DEFAULT" },
    { 0x72716c34, "TRACE_RAYS_DISPATCHER_DEFAULT" },
    { 0x61466939, "TRACE_RAYS_PREPARE_INDIRECT_DEFAULT" },
    { 0x416a672f, "UPDATE_ACCELERATION_STRUCTURE_STAGE_0_PREPARE_CGEO" },
    { 0x79354632, "UPDATE_ACCELERATION_STRUCTURE_STAGE_0_PREPARE_INST" },
    { 0x52396c4d, "UPDATE_ACCELERATION_STRUCTURE_STAGE_0_PREPARE_TRIS" },
    { 0x416a672f, "UPDATE_ACCELERATION_STRUCTURE_STAGE_0_PREPARE_V0_CGEO" },
    { 0x79354632, "UPDATE_ACCELERATION_STRUCTURE_STAGE_0_PREPARE_V0_INST" },
    { 0x52473676, "UPDATE_ACCELERATION_STRUCTURE_STAGE_0_PREPARE_V0_TRIS" },
    { 0x34334835, "UPDATE_ACCELERATION_STRUCTURE_STAGE_1_RECONSTRUCT_TREE_DEFAULT" },
    { 0x7141665a, "UPDATE_ACCELERATION_STRUCTURE_STAGE_1_RECONSTRUCT_TREE_V0_DEFAULT" },
    { 0x304a6d54, "UPDATE_ACCELERATION_STRUCTURE_STAGE_2_UPDATE_TREE_CGEO" },
    { 0x316c6148, "UPDATE_ACCELERATION_STRUCTURE_STAGE_2_UPDATE_TREE_INST" },
    { 0x6a6b5270, "UPDATE_ACCELERATION_STRUCTURE_STAGE_2_UPDATE_TREE_TRIS" },
    { 0x4a436736, "UPDATE_ACCELERATION_STRUCTURE_STAGE_2_UPDATE_TREE_V0_CGEO" },
    { 0x75746d51, "UPDATE_ACCELERATION_STRUCTURE_STAGE_2_UPDATE_TREE_V0_INST" },
    { 0x58453131, "UPDATE_ACCELERATION_STRUCTURE_STAGE_2_UPDATE_TREE_V0_TRIS" },
    { 0x2f6b5253, "UPDATE_ACCELERATION_STRUCTURE_STAGE_3_PACK_INTERNAL_NODES_DEFAULT" },
    { 0x776d5a33, "UPDATE_ACCELERATION_STRUCTURE_STAGE_3_PACK_INTERNAL_NODES_V0_DEFAULT" },
    { 0x736c5569, "VERTEX_PILOTS_DEFAULT" },
    { 0x65306557, "WRITE_ACCELERATION_STRUCTURE_PROPERTIES_DEFAULT" },
    { 0x5874336b, "XFB_CAPTURE_FAST_DEFAULT" },
    { 0x6c516d71, "XFB_CAPTURE_SLOW_DEFAULT" },
    { 0x4c4e2b38, "XFB_PREPARE_STREAM_DEFAULT" },
    { 0x3230547a, "VRS_COLOR_RAW_BARRIER_DEFAULT" },
    { 0x5656347a, "VRS_COLOR_WAR_BARRIER_DEFAULT" },
    { 0x77326466, "VRS_ZS_BARRIER_DEFAULT" }
  };
}

}  // namespace trace_processor
}  // namespace perfetto
