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

#include "src/trace_processor/importers/etw/etw_parser.h"

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_writer.h"
#include "perfetto/protozero/proto_decoder.h"
#include "protos/perfetto/trace/etw/etw.pbzero.h"
#include "protos/perfetto/trace/etw/etw_event.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "src/trace_processor/importers/common/parser_types.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/ftrace/sched_event_tracker.h"
#include "src/trace_processor/importers/ftrace/thread_state_tracker.h"
#include "src/trace_processor/importers/proto/packet_sequence_state.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

namespace {

using protozero::ConstBytes;
using protozero::ProtoDecoder;

}  // namespace
EtwParser::EtwParser(TraceProcessorContext* context) : context_(context) {
  // Build the lookup table for the strings inside etw events (e.g. the name of
  // etw event fields and the names of their args).
  for (size_t i = 0; i < GetEtwDescriptorsSize(); i++) {
    auto* descriptor = GetEtwMessageDescriptorForId(i);
    if (!descriptor->name) {
      etw_message_strings_.emplace_back();
      continue;
    }

    EtwMessageStrings etw_strings;
    etw_strings.message_name_id =
        context->storage->InternString(descriptor->name);

    for (size_t fid = 0; fid <= descriptor->max_field_id; fid++) {
      const auto& field = descriptor->fields[fid];
      if (!field.name)
        continue;
      etw_strings.field_name_ids[fid] =
          context->storage->InternString(field.name);
    }
    etw_message_strings_.emplace_back(etw_strings);
  }
}

util::Status EtwParser::ParseEtwEvent(uint32_t cpu,
                                      int64_t ts,
                                      const TracePacketData& data) {
  // TODO: REVISE IS IT NEEDED?   MaybeOnFirstFtraceEvent();
  using protos::pbzero::EtwTraceEvent;
  const TraceBlobView& event = data.packet;
  ProtoDecoder decoder(event.data(), event.length());

  for (auto fld = decoder.ReadField(); fld.valid(); fld = decoder.ReadField()) {
    bool is_metadata_field = fld.id() == EtwTraceEvent::kTimestampFieldNumber;
    if (is_metadata_field)
      continue;

    ConstBytes fld_bytes = fld.as_bytes();

    switch (fld.id()) {
      case EtwTraceEvent::kCSwitchFieldNumber: {
        ParseCSwitch(ts, cpu, fld_bytes);
        break;
      }
      case EtwTraceEvent::kReadyThreadFieldNumber: {
        ParseReadyThread(ts, fld_bytes);
        break;
      }
      default:
        break;
    }
  }

  PERFETTO_DCHECK(!decoder.bytes_left());
  return util::OkStatus();
}

void EtwParser::ParseCSwitch(int64_t timestamp, uint32_t cpu, ConstBytes blob) {
  protos::pbzero::CSwitchEtwEvent::Decoder cs(blob.data, blob.size);
  uint32_t prev_pid = static_cast<uint32_t>(cs.old_thread_id());
  uint32_t next_pid = static_cast<uint32_t>(cs.new_thread_id());
  SchedEventTracker::GetOrCreate(context_)->PushSchedSwitch(
      cpu, timestamp, prev_pid, "", cs.old_thread_priority(),
      cs.previous_c_state(), next_pid, "", cs.new_thread_priority());
}

void EtwParser::ParseReadyThread(int64_t timestamp, ConstBytes blob) {
  protos::pbzero::ReadyThreadEtwEvent::Decoder rt(blob.data, blob.size);
  uint32_t wakee_tid = static_cast<uint32_t>(rt.t_thread_id());
  StringId name_id = context_->storage->InternString("");
  auto wakee_utid = context_->process_tracker->UpdateThreadName(
      wakee_tid, name_id, ThreadNamePriority::kFtrace);
  UniqueTid utid = context_->process_tracker->GetOrCreateThread(wakee_tid);
  ThreadStateTracker::GetOrCreate(context_)->PushWakingEvent(timestamp,
                                                             wakee_utid, utid);
}

}  // namespace trace_processor
}  // namespace perfetto
