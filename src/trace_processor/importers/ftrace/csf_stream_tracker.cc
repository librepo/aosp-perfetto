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
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"

namespace perfetto {
namespace trace_processor {

static constexpr int NUM_CSGS = 8;
static constexpr int NUM_CSIS = 5;
static constexpr int MAX_ASYNC_DEPTH = 16;

static int64_t GetMaxDuration(CsfOpCode opcode) {
  // we know these instructions are very very fast (usually async even) but
  // they are also usually present at the end of a batch of instructions,
  // so if we don't limit the duration they visually stretch over CSG idle periods.
  if (opcode == CsfOpCode::SYNC_SET32 || opcode == CsfOpCode::SYNC_SET64 ||
      opcode == CsfOpCode::SYNC_ADD32 || opcode == CsfOpCode::SYNC_ADD64) {
    return 20000;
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

std::optional<std::string> CsfStreamTracker::GetTraceWaitDisplayName(const CsfInstruction& instr) {
  std::stringstream ss;

  ss << "WAIT ";

  uint16_t sb_mask = static_cast<uint16_t>((instr.instr >> 16) & 0xFFFF);

  // Waiting for nothing isn't very useful, don't show it  
  if (sb_mask == 0) {
    return std::nullopt;
  }

  ss << "0x" << std::hex << sb_mask << std::dec;

  return ss.str();
}

std::optional<std::string> CsfStreamTracker::GetTraceRunIdvsDisplayName(const CsfInstruction& instr) {
  std::stringstream ss;
  uint32_t num_tris = instr.r0 >> 4;

  ss << "IDVS " << GetShaderHashDisplayName(instr.r1) << " [" << num_tris << " Tris]";

  return ss.str();
}

std::optional<std::string> CsfStreamTracker::GetTraceRunComputeDisplayName(const CsfInstruction& instr) {
  std::stringstream ss;

  ss << "COMPUTE " << GetShaderHashDisplayName(instr.r1);

  return ss.str();
}

std::optional<std::string> CsfStreamTracker::GetInstrDisplayName(const CsfInstruction& instr) {
  CsfOpCode opcode = static_cast<CsfOpCode>(instr.instr >> 56);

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
    case CsfOpCode::SYNC_ADD32:
      return "SYNC_ADD";
    case CsfOpCode::SYNC_SET32:
      return "SYNC_SET";
    case CsfOpCode::SYNC_WAIT32:
      return "SYNC_WAIT";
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
    case CsfOpCode::SYNC_ADD64:
      return "SYNC_ADD";
    case CsfOpCode::SYNC_SET64:
      return "SYNC_SET";
    case CsfOpCode::SYNC_WAIT64:
      return "SYNC_WAIT64";
    case CsfOpCode::TRACE_RUN_FRAGMENT: {
      int width = static_cast<int>(instr.r1 & 0xFFFF) + 1;
      int height = static_cast<int>(instr.r1 >> 16) + 1;
      return "FRAG " + std::to_string(width) + "x" + std::to_string(height);
    }
    case CsfOpCode::TRACE_RUN_IDVS:
      return GetTraceRunIdvsDisplayName(instr);
    case CsfOpCode::TRACE_RUN_COMPUTE:
      return GetTraceRunComputeDisplayName(instr);
    case CsfOpCode::TRACE_RUN_FULLSCREEN:
      return "FULLSREEN";
    // I like set/wait more
    case CsfOpCode::TRACE_SHARED_SB_DEC:
      return "SHARED_SB_WAIT";
    case CsfOpCode::TRACE_SHARED_SB_INC:
      return "SHARED_SB_SET";
    case CsfOpCode::ENOP:
      return "ENOP";

    case CsfOpCode::TRACE_WAIT:
      return GetTraceWaitDisplayName(instr);
  }

  return "UNHANDLED " + std::to_string(static_cast<int>(opcode));
}

std::string CsfStreamTracker::GetAsyncTaskDisplayName(const AsyncTask& task) {
  if (task.opcode == CsfOpCode::TRACE_RUN_IDVS) {
    std::stringstream ss;
    ss << "IDVS " << GetShaderHashDisplayName(task.u.idvs.shader_hash) << " [" << task.u.idvs.total_triangle_count << " Tris]";
    return ss.str();
  } else if (task.opcode == CsfOpCode::TRACE_RUN_COMPUTE) {
    std::stringstream ss;
    ss << "COMPUTE " << GetShaderHashDisplayName(task.u.compute.shader_hash);
    return ss.str();
  } else if (task.opcode == CsfOpCode::TRACE_RUN_FRAGMENT) {
    return "FRAG " + std::to_string(task.u.fragment.width) + "x" + std::to_string(task.u.fragment.height);
  } else if (task.opcode == CsfOpCode::TRACE_RUN_FULLSCREEN) {
    return "FULLSCREEN";
  } else if (task.opcode == CsfOpCode::RUN_COMPUTE_INDIRECT) {
    return "INDIRECT COMPUTE";
  } else if (task.opcode == CsfOpCode::FLUSH_CACHE2) {
    std::stringstream ss;
    ss << "FLUSH [";

    if (task.u.flush_cache.l2_mode == 1) {
      ss << "L2_CLEAN ";
    } else if (task.u.flush_cache.l2_mode == 2) {
      ss << "L2_INVALIDATE ";
    }

    if (task.u.flush_cache.lsc_mode == 1) {
      ss << "LSC_CLEAN ";
    } else if (task.u.flush_cache.lsc_mode == 3) {
      ss << "LSC_INVALIDATE ";
    }

    if (task.u.flush_cache.other_mode == 2) {
      ss << "OTHER_INVALIDATE";
    }
    
    ss << "]";

    return ss.str();
  }

  return "UNHANDLED " + std::to_string(static_cast<int>(task.opcode));
}

static bool IsAsyncEvent(uint64_t instr) {
  CsfOpCode opcode = static_cast<CsfOpCode>(instr >> 56);

  return opcode == CsfOpCode::TRACE_RUN_FRAGMENT || opcode == CsfOpCode::TRACE_RUN_IDVS ||
         opcode == CsfOpCode::TRACE_RUN_COMPUTE || opcode == CsfOpCode::TRACE_RUN_FULLSCREEN;
}

static const char* CsiName(uint32_t csi) {
  switch (csi) {
    case 0:
      return "Compute";
    case 1:
      return "Advanced Geometry";
    case 2:
      return "Geometry";
    case 3:
      return "Fragment";
    case 4:
      return "Transfer";
    default:
      return "Unknown";
  }
}

static std::string GroupStreamName(uint32_t csg, uint32_t csi) {
  return "CSG " + std::to_string(csg) + " " + CsiName(csi);
}

static std::string GroupAsyncName(uint32_t csg) {
  return "CSG " + std::to_string(csg) + " ASYNC";
}

CsfStreamTracker::CsfStreamTracker(TraceProcessorContext* context)
    : context_(context),
      csf_stream_scope_id_(context->storage->InternString("csf_stream")),
      csf_stream_desc_id_(
          context->storage->InternString("A CSF stream event")) {
  csg_data.resize(NUM_CSGS);
  for (size_t i = 0; i < csg_data.size(); i++) {
    csg_data[i].active_stream_events.resize(NUM_CSIS, {});
    csg_data[i].prev_async_ts_end.resize(MAX_ASYNC_DEPTH, 0);

    StringId track_name_id = context_->storage->InternString(GroupAsyncName(i).c_str());
    for (size_t j = 0; j < MAX_ASYNC_DEPTH; j++) {
      csg_data[i].track_ids.push_back(context_->track_tracker->CreateGlobalAsyncTrack(track_name_id, kNullStringId));
    }
  }

  InitInternalShaderTable();
}

void CsfStreamTracker::ParseCsfStreamEvent(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfEmulatedInstructionFtraceEvent::Decoder evt(blob.data,
                                                                     blob.size);
  int64_t ts = static_cast<int64_t>(evt.ts());

  if (evt.emulation_result() == 0) { // emulated instruction
    CloseStreamEventIfNeeded(evt.csg(), evt.csi(), static_cast<int64_t>(evt.ts()));

    if (IsAsyncEvent(evt.instr())) {
      InsertAsyncTask(evt.csg(), evt.csi(), evt.instr(), ts, evt.r0(), evt.r1(), evt.r2());
    }

    CsfInstruction instr;
    instr.instr = evt.instr();
    instr.ts = static_cast<int64_t>(evt.ts());
    instr.r0 = evt.r0();
    instr.r1 = evt.r1();
    instr.r2 = evt.r2();

    csg_data[evt.csg()].active_stream_events[evt.csi()] = instr;
  } else if (evt.emulation_result() == 1) { // deferred complete
    ClearSbMask(evt.csg(), evt.csi(), static_cast<uint16_t>(evt.r0() & 0xFFFF), ts);
  } else if (evt.emulation_result() == 2) { // cache flush started
    InsertAsyncCacheFlush(evt.csg(), evt.csi(), evt.instr(), ts, static_cast<uint16_t>(evt.r0()));
  }
}

void CsfStreamTracker::ParseCsgSlotStarted(int64_t ts,
                                           protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSGSLOTSTARTREQFtraceEvent::Decoder evt(blob.data,
                                                                  blob.size);

  uint32_t csg_nr = static_cast<uint32_t>(evt.info_val());
  if (csg_nr >= NUM_CSGS) {
    return;
  }

  for (uint32_t csi = 0; csi < NUM_CSIS; csi++) {
    CloseStreamEventIfNeeded(csg_nr, csi, ts);
    ClearSbMask(csg_nr, csi, 0xFFFF, ts);
  }
}

void CsfStreamTracker::ParseCsgSlotCleaned(int64_t ts,
                                           protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSGSLOTCLEANEDFtraceEvent::Decoder evt(blob.data,
                                                                 blob.size);

  uint32_t csg_nr = static_cast<uint32_t>(evt.info_val());
  if (csg_nr >= NUM_CSGS) {
    return;
  }

  for (uint32_t csi = 0; csi < NUM_CSIS; csi++) {
    CloseStreamEventIfNeeded(csg_nr, csi, ts);
    ClearSbMask(csg_nr, csi, 0xFFFF, ts);
  }
}

void CsfStreamTracker::InsertAsyncTask(uint32_t csg, uint32_t csi, uint64_t instr, int64_t ts, uint32_t r0, uint32_t r1, uint32_t r2) {
  CsfOpCode opcode = static_cast<CsfOpCode>(instr >> 56);
  uint16_t sb_mask;

  (void)r2;

  if (opcode == CsfOpCode::TRACE_RUN_FRAGMENT || opcode == CsfOpCode::TRACE_RUN_IDVS ||
      opcode == CsfOpCode::TRACE_RUN_COMPUTE || opcode == CsfOpCode::TRACE_RUN_FULLSCREEN ||
      opcode == CsfOpCode::RUN_COMPUTE_INDIRECT) {
    uint16_t sb_entry = static_cast<uint16_t>(r0 & 0xF);
    sb_mask = static_cast<uint16_t>(1 << sb_entry);
  } else {
    PERFETTO_FATAL("Not an async instruction: %d", static_cast<int>(opcode));
    return;
  }

  AsyncTask task;
  task.opcode = opcode;
  task.csi = csi;
  task.start_ts = ts;
  task.sb_mask = sb_mask;

  if (opcode == CsfOpCode::TRACE_RUN_IDVS) {
    task.u.idvs.total_num_jobs = 1;
    task.u.idvs.total_triangle_count = r0 >> 4;
    task.u.idvs.shader_hash = r1;
  } else if (opcode == CsfOpCode::TRACE_RUN_COMPUTE) {
    task.u.compute.total_num_jobs = 1;
    task.u.compute.shader_hash = r1;
  } else if (opcode == CsfOpCode::TRACE_RUN_FRAGMENT) {
    task.u.fragment.width = static_cast<int>(r1 & 0xFFFF) + 1;
    task.u.fragment.height = static_cast<int>(r1 >> 16) + 1;
  }

  if (!TryMergeAsyncTask(csg, task)) {
    csg_data[csg].active_async_tasks.push_back(task);
  }
}

void CsfStreamTracker::InsertAsyncCacheFlush(uint32_t csg, uint32_t csi, uint64_t instr, int64_t ts, uint16_t sb_entry) {
  uint16_t sb_mask = static_cast<uint16_t>(1 << sb_entry);

  AsyncTask task;
  task.opcode = CsfOpCode::FLUSH_CACHE2;
  task.csi = csi;
  task.start_ts = ts;
  task.sb_mask = sb_mask;

  task.u.flush_cache.l2_mode = instr & 0xF;
  task.u.flush_cache.lsc_mode = (instr >> 4) & 0xF;
  task.u.flush_cache.other_mode = (instr >> 8) & 0xF;

  if (!TryMergeAsyncTask(csg, task)) {
    csg_data[csg].active_async_tasks.push_back(task);
  }
}

void CsfStreamTracker::CloseStreamEventIfNeeded(uint32_t csg, uint32_t csi, int64_t ts) {
  if (!csg_data[csg].active_stream_events[csi].has_value()) {
    return;
  }

  auto instr = *csg_data[csg].active_stream_events[csi];
  
  CsfOpCode opcode = static_cast<CsfOpCode>(instr.instr >> 56);
  if (opcode == CsfOpCode::TRACE_WAIT) {
    HandleWaitFinished(csg, csi, instr, ts);
  } else if (opcode == CsfOpCode::TRACE_SHARED_SB_INC) {
    HandleSharedSbIncFinished(csg, csi, instr, ts);
  } else if (opcode == CsfOpCode::TRACE_SHARED_SB_DEC) {
    HandleSharedSbDecFinished(csg, csi, instr, ts);
  }

  std::optional<std::string> slice_name = GetInstrDisplayName(instr);
  if (!slice_name.has_value()) {
    return;
  }

  std::string track_name = GroupStreamName(csg, csi);
  auto track_name_id = context_->storage->InternString(track_name.c_str());

  tables::GpuTrackTable::Row track(track_name_id);
  track.scope = csf_stream_scope_id_;
  track.description = csf_stream_desc_id_;

  TrackId track_id = context_->track_tracker->InternGpuTrack(track);

  int64_t duration = ts - instr.ts;
  duration = std::min(duration, GetMaxDuration(opcode));
  StringId title_id = context_->storage->InternString(slice_name->c_str());

  tables::SliceTable::Row row(instr.ts, duration, track_id, kNullStringId, title_id);
  context_->storage->mutable_slice_table()->Insert(row);

  csg_data[csg].active_stream_events[csi] = std::nullopt;
}

void CsfStreamTracker::HandleWaitFinished(uint32_t csg, uint32_t csi, const CsfInstruction& instr, int64_t ts) {
  uint16_t sb_mask = static_cast<uint16_t>((instr.instr >> 16) & 0xFFFF);

  ClearSbMask(csg, csi, sb_mask, ts);
}

void CsfStreamTracker::HandleSharedSbIncFinished(uint32_t csg, uint32_t csi, const CsfInstruction& instr, int64_t ts) {
  uint16_t sb_mask = static_cast<uint16_t>((instr.instr >> 16) & 0xFFFF);

  ClearSbMask(csg, csi, sb_mask, ts);
}

void CsfStreamTracker::HandleSharedSbDecFinished(uint32_t csg, uint32_t csi, const CsfInstruction& instr, int64_t ts) {
  // If a shared SB decrement finished, it implies that shared SB incs for the same SB entry also finished
  uint16_t sb_entry = static_cast<uint16_t>((instr.instr >> 48) & 0xF);

  (void)csi;

  for (size_t other_csi = 0; other_csi < NUM_CSIS; other_csi++) {
    if (!csg_data[csg].active_stream_events[other_csi].has_value()) {
      continue;
    }

    uint64_t other_instr = csg_data[csg].active_stream_events[other_csi]->instr;
    CsfOpCode other_opcode = static_cast<CsfOpCode>(other_instr >> 56);
    if (other_opcode != CsfOpCode::TRACE_SHARED_SB_INC) {
      continue;
    }

    uint16_t other_sb_entry = static_cast<uint16_t>((other_instr >> 48) & 0xF);
    if (other_sb_entry == sb_entry) {
      CloseStreamEventIfNeeded(csg, other_csi, ts);
    }
  }
}

void CsfStreamTracker::ClearSbMask(uint32_t csg, uint32_t csi, uint16_t sb_mask, int64_t ts) {
  auto& tasks = csg_data[csg].active_async_tasks;
  for (auto it = tasks.begin(); it != tasks.end();) {
    if (it->csi == csi) {
      it->sb_mask &= ~sb_mask;
      if (it->sb_mask == 0) {
        InsertAsyncTaskSlice(csg, *it, ts);
        it = tasks.erase(it);
        continue;
      }
    }

    ++it;
  }
}

void CsfStreamTracker::InsertAsyncTaskSlice(uint32_t csg, const AsyncTask& task, int64_t end_ts) {
  int64_t duration = end_ts - task.start_ts;
  uint8_t depth;

  if (duration <= 0) {
    return;
  }

  for (depth = 0; depth < MAX_ASYNC_DEPTH; depth++) {
    if (csg_data[csg].prev_async_ts_end[depth] < task.start_ts) {
      break;
    }
  }

  if (depth == MAX_ASYNC_DEPTH) {
    PERFETTO_LOG("No valid depth %lld %lld %lld %lld %lld", task.start_ts,
      csg_data[csg].prev_async_ts_end[0],
      csg_data[csg].prev_async_ts_end[1],
      csg_data[csg].prev_async_ts_end[2],
      csg_data[csg].prev_async_ts_end[3]);
    // skip
    return;
  }

  std::string slice_name = GetAsyncTaskDisplayName(task);

  TrackId track_id = csg_data[csg].track_ids[depth];
  StringId title_id = context_->storage->InternString(slice_name.c_str());

  tables::SliceTable::Row row(task.start_ts, duration, track_id, kNullStringId, title_id);
  context_->storage->mutable_slice_table()->Insert(row);

  csg_data[csg].prev_async_ts_end[depth] = end_ts;
}

bool CsfStreamTracker::TryMergeAsyncTask(uint32_t csg, const AsyncTask& task) {
  for (auto& existing_task : csg_data[csg].active_async_tasks) {
    if (existing_task.opcode == task.opcode && existing_task.sb_mask == task.sb_mask) {
      if (task.opcode == CsfOpCode::TRACE_RUN_IDVS && task.u.idvs.shader_hash == existing_task.u.idvs.shader_hash) {
        existing_task.u.idvs.total_num_jobs++;
        existing_task.u.idvs.total_triangle_count += task.u.idvs.total_triangle_count;
        return true;
      } else if (task.opcode == CsfOpCode::TRACE_RUN_COMPUTE && task.u.compute.shader_hash == existing_task.u.compute.shader_hash) {
        existing_task.u.compute.total_num_jobs++;
        return true;
      }
    }
  }

  return false;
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
