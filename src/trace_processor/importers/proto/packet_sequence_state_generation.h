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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PACKET_SEQUENCE_STATE_GENERATION_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PACKET_SEQUENCE_STATE_GENERATION_H_

#include <optional>

#include "perfetto/trace_processor/ref_counted.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/proto/incremental_state.h"
#include "src/trace_processor/util/interned_message_view.h"

#include "protos/perfetto/trace/trace_packet_defaults.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

namespace perfetto {
namespace trace_processor {

class TrackEventSequenceState;
class TraceProcessorContext;

class PacketSequenceStateGeneration : public RefCounted {
 public:
  static RefPtr<PacketSequenceStateGeneration> Create(
      RefPtr<IncrementalState> incremental_state) {
    return RefPtr<PacketSequenceStateGeneration>(
        new PacketSequenceStateGeneration(std::move(incremental_state)));
  }

  static RefPtr<PacketSequenceStateGeneration> CreateForNewDefaults(
      PacketSequenceStateGeneration& prev,
      TraceBlobView trace_packet_defaults) {
    return RefPtr<PacketSequenceStateGeneration>(
        new PacketSequenceStateGeneration(prev.incremental_state_,
                                          std::move(trace_packet_defaults)));
  }

  bool pid_and_tid_valid() const {
    return incremental_state_->track_event_sequence_state()
        ->pid_and_tid_valid();
  }
  int32_t pid() const {
    return incremental_state_->track_event_sequence_state()->pid();
  }
  int32_t tid() const {
    return incremental_state_->track_event_sequence_state()->tid();
  }

  // Returns |nullptr| if the message with the given |iid| was not found (also
  // records a stat in this case).
  template <uint32_t FieldId, typename MessageType>
  typename MessageType::Decoder* LookupInternedMessage(uint64_t iid) {
    return incremental_state_->LookupInternedMessage<FieldId, MessageType>(iid);
  }

  InternedMessageView* GetInternedMessageView(uint32_t field_id,
                                              uint64_t iid) const {
    return incremental_state_->GetInternedMessageView(field_id, iid);
  }

  // Returns |nullptr| if no defaults were set.
  InternedMessageView* GetTracePacketDefaultsView() {
    if (!trace_packet_defaults_.has_value()) {
      return nullptr;
    }

    return &*trace_packet_defaults_;
  }

  // Returns |nullptr| if no defaults were set.
  protos::pbzero::TracePacketDefaults::Decoder* GetTracePacketDefaults() {
    if (!trace_packet_defaults_.has_value()) {
      return nullptr;
    }
    return trace_packet_defaults_
        ->GetOrCreateDecoder<protos::pbzero::TracePacketDefaults>();
  }

  // Returns |nullptr| if no TrackEventDefaults were set.
  protos::pbzero::TrackEventDefaults::Decoder* GetTrackEventDefaults() {
    auto* packet_defaults_view = GetTracePacketDefaultsView();
    if (packet_defaults_view) {
      auto* track_event_defaults_view =
          packet_defaults_view
              ->GetOrCreateSubmessageView<protos::pbzero::TracePacketDefaults,
                                          protos::pbzero::TracePacketDefaults::
                                              kTrackEventDefaultsFieldNumber>();
      if (track_event_defaults_view) {
        return track_event_defaults_view
            ->GetOrCreateDecoder<protos::pbzero::TrackEventDefaults>();
      }
    }
    return nullptr;
  }

  // See comment in IncrementalState::GetCustomState
  template <typename T>
  std::remove_cv_t<T>* GetCustomIncrementalState() {
    return incremental_state_->GetCustomState<T>();
  }

  int64_t IncrementAndGetTrackEventTimeNs(int64_t delta_ns) {
    return incremental_state_->track_event_sequence_state()
        ->IncrementAndGetTrackEventTimeNs(delta_ns);
  }

  int64_t IncrementAndGetTrackEventThreadTimeNs(int64_t delta_ns) {
    return incremental_state_->track_event_sequence_state()
        ->IncrementAndGetTrackEventThreadTimeNs(delta_ns);
  }

  int64_t IncrementAndGetTrackEventThreadInstructionCount(int64_t delta) {
    return incremental_state_->track_event_sequence_state()
        ->IncrementAndGetTrackEventThreadInstructionCount(delta);
  }

  bool track_event_timestamps_valid() const {
    return incremental_state_->track_event_sequence_state()->timestamps_valid();
  }

  void SetThreadDescriptor(
      const protos::pbzero::ThreadDescriptor::Decoder& descriptor) {
    incremental_state_->track_event_sequence_state()->SetThreadDescriptor(
        descriptor);
  }

  // TODO(carlscab): Nobody other than `ProtoTraceReader` should care about
  // this. Remove.
  bool IsIncrementalStateValid() const {
    return incremental_state_->is_valid();
  }

 private:
  explicit PacketSequenceStateGeneration(
      RefPtr<IncrementalState> incremental_state)
      : incremental_state_(std::move(incremental_state)) {}
  PacketSequenceStateGeneration(RefPtr<IncrementalState> incremental_state,
                                TraceBlobView trace_packet_defaults)
      : incremental_state_(std::move(incremental_state)),
        trace_packet_defaults_(std::move(trace_packet_defaults)) {}

  RefPtr<IncrementalState> incremental_state_;
  std::optional<InternedMessageView> trace_packet_defaults_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PACKET_SEQUENCE_STATE_GENERATION_H_
