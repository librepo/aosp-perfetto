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
  ENOP = 0x80
};

static std::optional<std::string> GetTraceWaitDisplayName(uint64_t instr, uint32_t r0, uint32_t r1, uint32_t r2) {
  std::stringstream ss;
  uint16_t sb_mask;

  (void)r1;
  (void)r2;

  ss << "WAIT ";

  if (instr & (1ull << 33)) {
    // indirect wait
    sb_mask = static_cast<uint16_t>(r0 & 0xFFFF);
  } else {
    sb_mask = static_cast<uint16_t>((instr >> 16) & 0xFFFF);
  }

  // Waiting for nothing isn't very useful, don't show it  
  if (sb_mask == 0) {
    return std::nullopt;
  }

  // Waiting for load/stores to finish, too many of these to be useful
  if (sb_mask == 1) {
    return std::nullopt;
  }

  if (sb_mask == 0xFF) {
    ss << "all";
  } else {
    ss << "0x" << std::hex << sb_mask << std::dec;
  }

  return ss.str();
}

static std::optional<std::string> GetDisplayName(uint64_t instr, uint32_t r0, uint32_t r1, uint32_t r2) {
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

    // These are emulated, but not interesting to show as a timeline slice
    case CsfOpCode::SYNC_ADD32:
    case CsfOpCode::SYNC_SET32:
    case CsfOpCode::SYNC_ADD64:
    case CsfOpCode::SYNC_SET64:
      return std::nullopt;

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
    case CsfOpCode::SYNC_WAIT32:
      return "SYNC_WAIT32";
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
    case CsfOpCode::SYNC_WAIT64:
      return "SYNC_WAIT64";
    case CsfOpCode::TRACE_RUN_FRAGMENT:
      return "RUN_FRAGMENT";
    case CsfOpCode::ENOP:
      return "ENOP";

    case CsfOpCode::TRACE_WAIT:
      return GetTraceWaitDisplayName(instr, r0, r1, r2);
  }

  return "UNHANDLED " + std::to_string(static_cast<int>(opcode));
}

static const char* csi_name(uint32_t csi) {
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

static std::string group_stream_name(uint32_t csg, uint32_t csi) {
  return "CSG " + std::to_string(csg) + " " + csi_name(csi);
}

CsfStreamTracker::CsfStreamTracker(TraceProcessorContext* context)
    : context_(context),
      csf_stream_scope_id_(context->storage->InternString("csf_stream")),
      csf_stream_desc_id_(
          context->storage->InternString("A CSF stream event")) {}

void CsfStreamTracker::ParseCsfStreamEvent(protozero::ConstBytes blob) {
  protos::pbzero::MaliCsfEmulatedInstructionFtraceEvent::Decoder evt(blob.data,
                                                                     blob.size);
  (void)context_;

  std::string track_name = group_stream_name(evt.csg(), evt.csi());
  auto track_name_id = context_->storage->InternString(track_name.c_str());

  tables::GpuTrackTable::Row track(track_name_id);
  track.scope = csf_stream_scope_id_;
  track.description = csf_stream_desc_id_;

  TrackId track_id = context_->track_tracker->InternGpuTrack(track);

  CloseSliceIfNeeded(track_name, track_id, static_cast<int64_t>(evt.ts()));

  ActiveEvent new_event;
  new_event.instr = evt.instr();
  new_event.ts = evt.ts();
  new_event.r0 = evt.r0();
  new_event.r1 = evt.r1();
  new_event.r2 = evt.r2();

  current_events[track_name] = new_event;
}

void CsfStreamTracker::ParseCsgSlotCleaned(int64_t ts,
                                           protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSGSLOTCLEANEDFtraceEvent::Decoder evt(blob.data,
                                                                 blob.size);

  uint32_t csg_nr = static_cast<uint32_t>(evt.info_val());

  for (uint32_t csi = 0; csi <= 4; csi++) {
    std::string track_name = group_stream_name(csg_nr, csi);
    auto track_name_id = context_->storage->InternString(track_name.c_str());

    tables::GpuTrackTable::Row track(track_name_id);
    track.scope = csf_stream_scope_id_;
    track.description = csf_stream_desc_id_;

    TrackId track_id = context_->track_tracker->InternGpuTrack(track);

    CloseSliceIfNeeded(track_name, track_id, ts);
  }
}

void CsfStreamTracker::CloseSliceIfNeeded(const std::string& track_name,
                                          TrackId track_id,
                                          int64_t ts) {
  auto it = current_events.find(track_name);
  if (it != current_events.end()) {
    // close active slice if needed
    std::optional<std::string> slice_name = GetDisplayName(it->second.instr, it->second.r0, it->second.r1, it->second.r2);

    if (slice_name.has_value()) {
      int64_t duration = ts - static_cast<int64_t>(it->second.ts);
      StringId title_id = context_->storage->InternString(slice_name->c_str());

      tables::SliceTable::Row row(static_cast<int64_t>(it->second.ts), duration,
                                  track_id, kNullStringId, title_id);
      context_->storage->mutable_slice_table()->Insert(row);
      current_events.erase(it);
    }
  }
}

}  // namespace trace_processor
}  // namespace perfetto
