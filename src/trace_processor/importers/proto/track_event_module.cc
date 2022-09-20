/*
 * Copyright (C) 2019 The Android Open Source Project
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
#include "src/trace_processor/importers/proto/track_event_module.h"

#include "perfetto/base/build_config.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/proto/track_event_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/config/data_source_config.pbzero.h"
#include "protos/perfetto/config/trace_config.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/track_event/track_descriptor.pbzero.h"

namespace perfetto {
namespace trace_processor {

using perfetto::protos::pbzero::TracePacket;

TrackEventModule::TrackEventModule(TraceProcessorContext* context)
    : track_event_tracker_(new TrackEventTracker(context)),
      tokenizer_(context, track_event_tracker_.get()),
      parser_(context, track_event_tracker_.get()) {
  RegisterForField(TracePacket::kTrackEventFieldNumber, context);
  RegisterForField(TracePacket::kTrackDescriptorFieldNumber, context);
  RegisterForField(TracePacket::kThreadDescriptorFieldNumber, context);
  RegisterForField(TracePacket::kProcessDescriptorFieldNumber, context);
}

TrackEventModule::~TrackEventModule() {
  PERFETTO_ELOG("~TrackEventModule()");
  /*
  PERFETTO_ELOG("ALL: %zu", all_.size());
  for (const auto& item : all_) {
    std::string s = std::to_string(item.first);
    s += ":";
    for (const auto& v : item.second) {
      s += " " + std::to_string(v);
    }
    PERFETTO_ELOG("Item %s", s.c_str());
  }
  */
  const std::vector<int64_t> ts = {1183975004291850ll, 1183980008871850ll};
  PERFETTO_ELOG("With Process: %zu", seq_id_to_ts_.size());
  for (const auto& item : seq_id_to_ts_) {
    std::string s = std::to_string(item.first);
    s += ":";
    for (const auto& v : item.second) {
      s += " " + std::to_string(static_cast<double>(std::min(
                                    std::abs(ts[0] - v), std::abs(ts[1] - v))) /
                                1e9);
    }
    PERFETTO_ELOG("Item %s", s.c_str());

    /*
    const auto& gs = all_[item.first];
    s = std::to_string(item.first);
    s += ":";
    for (const auto& v : gs) {
      s += " " + std::to_string(v);
    }
    PERFETTO_ELOG("All  %s", s.c_str());

    if (gs != item.second) {
      PERFETTO_ELOG("PROCESS DESCRIPTOR MISSING!");
    }
    */
  }
}

ModuleResult TrackEventModule::TokenizePacket(
    const TracePacket::Decoder& decoder,
    TraceBlobView* packet,
    int64_t packet_timestamp,
    PacketSequenceState* state,
    uint32_t field_id) {
  switch (field_id) {
    case TracePacket::kTrackDescriptorFieldNumber:
      return tokenizer_.TokenizeTrackDescriptorPacket(state, decoder,
                                                      packet_timestamp);
    case TracePacket::kTrackEventFieldNumber:
      tokenizer_.TokenizeTrackEventPacket(state, decoder, packet,
                                          packet_timestamp);
      return ModuleResult::Handled();
    case TracePacket::kThreadDescriptorFieldNumber:
      // TODO(eseckler): Remove once Chrome has switched to TrackDescriptors.
      return tokenizer_.TokenizeThreadDescriptorPacket(state, decoder);
  }
  return ModuleResult::Ignored();
}

void TrackEventModule::ParseTrackEventData(const TracePacket::Decoder& decoder,
                                           int64_t ts,
                                           const TrackEventData& data) {
  parser_.ParseTrackEvent(ts, &data, decoder.track_event(),
                          decoder.trusted_packet_sequence_id());
}

void TrackEventModule::ParseTracePacketData(const TracePacket::Decoder& decoder,
                                            int64_t ts,
                                            const TracePacketData&,
                                            uint32_t field_id) {
  auto seq_id = decoder.trusted_packet_sequence_id();
  auto& gs = all_[seq_id];
  if (gs.empty() || gs.back() != ts) {
    gs.push_back(ts);
  }
  switch (field_id) {
    case TracePacket::kTrackDescriptorFieldNumber: {
      // PERFETTO_ELOG("TrackEventModule::ParseTrackDescriptor
      // generation_index=%zu",
      // ttp.track_event_data.sequence_state->generation_index());
      protos::pbzero::TrackDescriptor::Decoder inner_decoder(
          decoder.track_descriptor());
      if (inner_decoder.has_process()) {
        seq_id_to_ts_[seq_id].push_back(ts);
      }
      parser_.ParseTrackDescriptor(decoder.track_descriptor(),
                                   decoder.trusted_packet_sequence_id());
      break;
    }
    case TracePacket::kProcessDescriptorFieldNumber:
      // TODO(eseckler): Remove once Chrome has switched to TrackDescriptors.
      parser_.ParseProcessDescriptor(decoder.process_descriptor());
      break;
    case TracePacket::kThreadDescriptorFieldNumber:
      // TODO(eseckler): Remove once Chrome has switched to TrackDescriptors.
      parser_.ParseThreadDescriptor(decoder.thread_descriptor());
      break;
    case TracePacket::kTrackEventFieldNumber:
      PERFETTO_DFATAL("Wrong TracePacket number");
  }
}

void TrackEventModule::OnIncrementalStateCleared(uint32_t packet_sequence_id) {
  track_event_tracker_->OnIncrementalStateCleared(packet_sequence_id);
}

void TrackEventModule::OnFirstPacketOnSequence(uint32_t packet_sequence_id) {
  track_event_tracker_->OnFirstPacketOnSequence(packet_sequence_id);
}

}  // namespace trace_processor
}  // namespace perfetto
