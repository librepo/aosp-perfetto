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

#include "src/trace_processor/importers/ftrace/mali_gpu_event_tracker.h"

#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/ftrace/mali.pbzero.h"
#include "src/trace_processor/importers/common/async_track_set_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"

namespace perfetto {
namespace trace_processor {

MaliGpuEventTracker::MaliGpuEventTracker(TraceProcessorContext* context)
    : context_(context),
      mali_KCPU_CQS_SET_id_(
          context->storage->InternString("mali_KCPU_CQS_SET")),
      mali_KCPU_CQS_WAIT_id_(
          context->storage->InternString("mali_KCPU_CQS_WAIT")),
      mali_KCPU_FENCE_SIGNAL_id_(
          context->storage->InternString("mali_KCPU_FENCE_SIGNAL")),
      mali_KCPU_FENCE_WAIT_id_(
          context->storage->InternString("mali_KCPU_FENCE_WAIT")),
      mali_CSF_INTERRUPT_id_(
          context->storage->InternString("mali_CSF_INTERRUPT")),
      mali_CSF_INTERRUPT_info_val_id_(
          context->storage->InternString("info_val")),
      current_mcu_state(-1),
      in_protected_mode(false),
      mcu_state_open(false) {}

void MaliGpuEventTracker::ParseMaliGpuEvent(int64_t ts,
                                            uint32_t field_id,
                                            uint32_t pid) {
  using protos::pbzero::FtraceEvent;

  // It seems like it is not correct to add to add any of these slices
  // in the normal thread slice track since they are not guaranteed to
  // be correctly nested with respect to atrace events.
  // For now just disable all mali events by early returning here.
  // TODO(b/294866695): Consider how to best visualise these events.
  if (ts != 0) {
    return;
  }

  UniqueTid utid = context_->process_tracker->GetOrCreateThread(pid);
  TrackId track_id = context_->track_tracker->InternThreadTrack(utid);

  switch (field_id) {
    case FtraceEvent::kMaliMaliKCPUCQSSETFieldNumber: {
      ParseMaliKcpuCqsSet(ts, track_id);
      break;
    }
    case FtraceEvent::kMaliMaliKCPUCQSWAITSTARTFieldNumber: {
      ParseMaliKcpuCqsWaitStart(ts, track_id);
      break;
    }
    case FtraceEvent::kMaliMaliKCPUCQSWAITENDFieldNumber: {
      ParseMaliKcpuCqsWaitEnd(ts, track_id);
      break;
    }
    case FtraceEvent::kMaliMaliKCPUFENCESIGNALFieldNumber: {
      ParseMaliKcpuFenceSignal(ts, track_id);
      break;
    }
    case FtraceEvent::kMaliMaliKCPUFENCEWAITSTARTFieldNumber: {
      ParseMaliKcpuFenceWaitStart(ts, track_id);
      break;
    }
    case FtraceEvent::kMaliMaliKCPUFENCEWAITENDFieldNumber: {
      ParseMaliKcpuFenceWaitEnd(ts, track_id);
      break;
    }
    default:
      PERFETTO_DFATAL("Unexpected field id");
      break;
  }
}

void MaliGpuEventTracker::ParseMaliGpuIrqEvent(int64_t ts,
                                               uint32_t field_id,
                                               uint32_t cpu,
                                               protozero::ConstBytes blob) {
  using protos::pbzero::FtraceEvent;

  // Since these events are called from an interrupt context they cannot be
  // associated to a single process or thread. Add to a custom Mali Irq track
  // instead.
  base::StackString<255> track_name("Mali Irq Cpu %d", cpu);
  StringId track_name_id =
      context_->storage->InternString(track_name.string_view());
  TrackId track_id =
      context_->track_tracker->InternCpuTrack(track_name_id, cpu);

  switch (field_id) {
    case FtraceEvent::kMaliMaliCSFINTERRUPTSTARTFieldNumber: {
      ParseMaliCSFInterruptStart(ts, track_id, blob);
      break;
    }
    case FtraceEvent::kMaliMaliCSFINTERRUPTENDFieldNumber: {
      ParseMaliCSFInterruptEnd(ts, track_id, blob);
      break;
    }
    default:
      PERFETTO_DFATAL("Unexpected field id");
      break;
  }
}

void MaliGpuEventTracker::ParseMaliGpuCsgEvent(int64_t timestamp,
                                               uint32_t field_id,
                                               protozero::ConstBytes blob) {
  using protos::pbzero::FtraceEvent;

  switch (field_id) {
    case FtraceEvent::kMaliMaliCSGSLOTSTARTREQFieldNumber: {
      ParseMaliCsgSlotProgrammed(timestamp, blob);
      break;
    }
    case FtraceEvent::kMaliMaliCSGSLOTCLEANEDFieldNumber: {
      ParseMaliCsgSlotCleaned(timestamp, blob);
      break;
    }
    case FtraceEvent::kMaliMaliCSGSLOTPRIOUPDATEFieldNumber: {
      ParseMaliCsgSlotPrioUpdated(timestamp, blob);
      break;
    }
    default:
      PERFETTO_DFATAL("Unexpected field id");
      break;
  }
}

void MaliGpuEventTracker::ParseMaliKcpuCqsSet(int64_t timestamp,
                                              TrackId track_id) {
  context_->slice_tracker->Scoped(timestamp, track_id, kNullStringId,
                                  mali_KCPU_CQS_SET_id_, 0);
}

void MaliGpuEventTracker::ParseMaliKcpuCqsWaitStart(int64_t timestamp,
                                                    TrackId track_id) {
  // TODO(b/294866695): Remove
  if (base::GetSysPageSize()) {
    PERFETTO_FATAL("This causes incorrectly nested slices at present.");
  }
  context_->slice_tracker->Begin(timestamp, track_id, kNullStringId,
                                 mali_KCPU_CQS_WAIT_id_);
}

void MaliGpuEventTracker::ParseMaliKcpuCqsWaitEnd(int64_t timestamp,
                                                  TrackId track_id) {
  context_->slice_tracker->End(timestamp, track_id, kNullStringId,
                               mali_KCPU_CQS_WAIT_id_);
}

void MaliGpuEventTracker::ParseMaliKcpuFenceSignal(int64_t timestamp,
                                                   TrackId track_id) {
  context_->slice_tracker->Scoped(timestamp, track_id, kNullStringId,
                                  mali_KCPU_FENCE_SIGNAL_id_, 0);
}

void MaliGpuEventTracker::ParseMaliKcpuFenceWaitStart(int64_t timestamp,
                                                      TrackId track_id) {
  context_->slice_tracker->Begin(timestamp, track_id, kNullStringId,
                                 mali_KCPU_FENCE_WAIT_id_);
}

void MaliGpuEventTracker::ParseMaliKcpuFenceWaitEnd(int64_t timestamp,
                                                    TrackId track_id) {
  context_->slice_tracker->End(timestamp, track_id, kNullStringId,
                               mali_KCPU_FENCE_WAIT_id_);
}

void MaliGpuEventTracker::ParseMaliCSFInterruptStart(
    int64_t timestamp,
    TrackId track_id,
    protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSFINTERRUPTSTARTFtraceEvent::Decoder evt(blob.data,
                                                                    blob.size);
  auto args_inserter = [this, &evt](ArgsTracker::BoundInserter* inserter) {
    inserter->AddArg(mali_CSF_INTERRUPT_info_val_id_,
                     Variadic::UnsignedInteger(evt.info_val()));
  };

  context_->slice_tracker->Begin(timestamp, track_id, kNullStringId,
                                 mali_CSF_INTERRUPT_id_, args_inserter);
}

void MaliGpuEventTracker::ParseMaliCSFInterruptEnd(int64_t timestamp,
                                                   TrackId track_id,
                                                   protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSFINTERRUPTSTARTFtraceEvent::Decoder evt(blob.data,
                                                                    blob.size);
  auto args_inserter = [this, &evt](ArgsTracker::BoundInserter* inserter) {
    inserter->AddArg(mali_CSF_INTERRUPT_info_val_id_,
                     Variadic::UnsignedInteger(evt.info_val()));
  };

  context_->slice_tracker->End(timestamp, track_id, kNullStringId,
                               mali_CSF_INTERRUPT_id_, args_inserter);
}

void MaliGpuEventTracker::ParseMaliPmMcuStateUpdated(
    int64_t timestamp,
    protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliPmMcuStateFtraceEvent::Decoder evt(blob.data,
                                                             blob.size);

  current_mcu_state = static_cast<int>(evt.to());
  UpdateMcuStateSlice(timestamp);
}

void MaliGpuEventTracker::ParseMaliProtectedModeUpdated(
    int64_t timestamp,
    protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliProtectedModeFtraceEvent::Decoder evt(blob.data,
                                                                blob.size);

  in_protected_mode = evt.protm() != 0;
  UpdateMcuStateSlice(timestamp);
}

void MaliGpuEventTracker::UpdateMcuStateSlice(int64_t timestamp) {
  base::StackString<255> track_name("Mali MCU state");
  StringId track_name_id =
      context_->storage->InternString(track_name.string_view());
  TrackId track_id = context_->track_tracker->InternCpuTrack(track_name_id, 0);

  if (mcu_state_open) {
    context_->slice_tracker->End(timestamp, track_id, kNullStringId,
                                 kNullStringId);
  }

  mcu_state_open = true;
  context_->slice_tracker->Begin(timestamp, track_id, kNullStringId,
                                 GetMcuStateDisplayName());
}

static const char* GetMcuStateName(int mcu_state) {
  switch (mcu_state) {
    // state is -1 before we get an ftrace event, assume GPU is on since that
    // is the most likely scenario.
    case -1:
      return "ON";
    case 0:
      return "OFF";
    case 1:
      return "PEND_ON_RELOAD";
    case 2:
      return "ON_GLB_REINIT_PEND";
    case 3:
      return "ON_HWCNT_ENABLE";
    case 4:
      return "ON";
    case 5:
      return "ON_CORE_ATTR_UPDATE_PEND";
    case 6:
      return "ON_HWCNT_DISABLE";
    case 7:
      return "ON_HALT";
    case 8:
      return "ON_PEND_HALT";
    case 9:
      return "POWER_DOWN";
    case 10:
      return "PEND_OFF";
    case 11:
      return "RESET_WAIT";
    case 12:
      return "HCTL_SHADERS_PEND_ON";
    case 13:
      return "HCTL_CORES_NOTIFY_PEND";
    case 14:
      return "HCTL_MCU_ON_RECHECK";
    case 15:
      return "HCTL_SHADERS_READY_OFF";
    case 16:
      return "HCTL_SHADERS_PEND_OFF";
    case 17:
      return "HCTL_CORES_DOWN_SCALE_NOTIFY_PEND";
    case 18:
      return "HCTL_CORE_INACTIVE_PEND";
    case 19:
      return "HCTL_SHADERS_CORE_OFF_PEND";
    case 20:
      return "ON_SLEEP_INITIATE";
    case 21:
      return "ON_PEND_SLEEP";
    case 22:
      return "IN_SLEEP";
    default:
      return "INVALID";
  }
}

StringId MaliGpuEventTracker::GetMcuStateDisplayName() {
  base::StackString<255> name("%s%s", in_protected_mode ? "[PROT] " : "",
                              GetMcuStateName(current_mcu_state));

  return context_->storage->InternString(name.string_view());
}

void MaliGpuEventTracker::ParseMaliCsgSlotProgrammed(
    int64_t timestamp,
    protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSGSLOTSTARTREQFtraceEvent::Decoder evt(blob.data,
                                                                  blob.size);

  if (evt.csg_nr() < 0) {
    // This happens when the driver outputs a trace event with a NULL queue,
    // which is not interesting to us.
    return;
  }

  int csg_nr = evt.csg_nr();
  if (!AllocateSlotInfoIfNeeded(csg_nr)) {
    return;
  }

  size_t csg_ind = static_cast<size_t>(csg_nr);

  const auto& thread_table = context_->storage->thread_table();
  const auto& process_table = context_->storage->process_table();
  auto utid = context_->process_tracker->GetOrCreateThread(
      static_cast<uint32_t>(evt.kctx_tgid()));

  StringId process_name_id = kNullStringId;

  auto upid_opt = thread_table.upid()[utid];
  if (upid_opt.has_value()) {
    auto pid_name_opt = process_table.name()[*upid_opt];
    if (pid_name_opt.has_value()) {
      process_name_id = *pid_name_opt;
    }
  }

  csg_slots_[csg_ind].process_name_id = process_name_id;
  csg_slots_[csg_ind].prio = static_cast<int>(evt.slot_prio());

  UpdateCsgSlice(timestamp, csg_nr, true);
}

void MaliGpuEventTracker::ParseMaliCsgSlotCleaned(int64_t timestamp,
                                                  protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSGSLOTCLEANEDFtraceEvent::Decoder evt(blob.data,
                                                                 blob.size);

  int csg_nr = static_cast<int>(evt.info_val());
  if (!AllocateSlotInfoIfNeeded(csg_nr)) {
    return;
  }

  UpdateCsgSlice(timestamp, csg_nr, false);
}

void MaliGpuEventTracker::ParseMaliCsgSlotPrioUpdated(
    int64_t timestamp,
    protozero::ConstBytes blob) {
  protos::pbzero::MaliMaliCSGSLOTPRIOUPDATEFtraceEvent::Decoder evt(blob.data,
                                                                    blob.size);
  int csg_nr = evt.csg_nr();
  if (!AllocateSlotInfoIfNeeded(csg_nr)) {
    return;
  }

  csg_slots_[static_cast<size_t>(csg_nr)].prio =
      static_cast<int>(evt.slot_prio());

  UpdateCsgSlice(timestamp, csg_nr, true);
}

void MaliGpuEventTracker::UpdateCsgSlice(int64_t timestamp,
                                         int csg_nr,
                                         bool occupied) {
  // TODO: explain
  base::StackString<255> track_name("Mali CSG slot %d", csg_nr);
  StringId track_name_id =
      context_->storage->InternString(track_name.string_view());

  // TODO: not cpu track
  TrackId track_id = context_->track_tracker->InternCpuTrack(
      track_name_id, static_cast<uint32_t>(csg_nr));

  if (!occupied) {
    if (csg_slots_[static_cast<size_t>(csg_nr)].occupied) {
      context_->slice_tracker->End(timestamp, track_id, kNullStringId,
                                   kNullStringId);
      csg_slots_[static_cast<size_t>(csg_nr)].occupied = false;
    }
  } else {
    // Since we display properties in the slice name, we need to end and restart
    // the slice if any of the properties changes.
    if (csg_slots_[static_cast<size_t>(csg_nr)].occupied) {
      context_->slice_tracker->End(timestamp, track_id, kNullStringId,
                                   kNullStringId);
    }

    context_->slice_tracker->Begin(
        timestamp, track_id, kNullStringId,
        GetCsgDisplayName(csg_slots_[static_cast<size_t>(csg_nr)]));
    csg_slots_[static_cast<size_t>(csg_nr)].occupied = true;
  }
}

bool MaliGpuEventTracker::AllocateSlotInfoIfNeeded(int csg_nr) {
  if (csg_nr < 0 || csg_nr >= 64) {
    PERFETTO_ELOG("Got invalid csg_nr=%d, ignoring", csg_nr);
    return false;
  }

  if (csg_slots_.size() <= static_cast<size_t>(csg_nr)) {
    csg_slots_.resize(static_cast<size_t>(csg_nr + 1));
  }

  return true;
}

StringId MaliGpuEventTracker::GetCsgDisplayName(const CsgSlotInfo& slot_info) {
  base::StackString<255> display_name(
      "%s [PRIO=%d]",
      context_->storage->string_pool().Get(slot_info.process_name_id).c_str(),
      slot_info.prio);
  return context_->storage->InternString(display_name.string_view());
}
}  // namespace trace_processor
}  // namespace perfetto
