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

#include "create_packet_filters.h"

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

#include "../framework/framework.h"

namespace perfetto::trace_redaction {

base::Status CreatePacketFilters::Invoke(Context* context) const {
  // A trace packet can test "is present" using:
  //
  //   protos::pbzero::TracePacket_Decoder d;
  //   d.FindField(fieldId);

  context->packet_allow_list = {
      protos::pbzero::TracePacket::FieldMetadata_ProcessTree::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_ProcessStats::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_ClockSnapshot::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_SysStats::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_TraceConfig::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_TraceStats::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_SystemInfo::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_Trigger::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_CpuInfo::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_ServiceEvent::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_InitialDisplayState::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_FrameTimelineEvent::kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_AndroidSystemProperty::
          kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_SynchronizationMarker::
          kFieldId,
      protos::pbzero::TracePacket::FieldMetadata_FtraceEvents::kFieldId,
  };

  context->ftrace_event_allow_list = {
      protos::pbzero::FtraceEvent::FieldMetadata_CpuFrequency::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_CpuIdle::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_DmaHeapStat::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_IonBufferCreate::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_IonBufferDestroy::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_IonHeapGrow::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_IonHeapShrink::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_IonStat::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_RssStat::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_RssStatThrottled::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_SchedBlockedReason::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_SchedProcessFree::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_SchedSwitch::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_SchedWaking::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_SuspendResume::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_TaskNewtask::kFieldId,
      protos::pbzero::FtraceEvent::FieldMetadata_TaskRename::kFieldId};

  return base::OkStatus();
}

}  // namespace perfetto::trace_redaction
