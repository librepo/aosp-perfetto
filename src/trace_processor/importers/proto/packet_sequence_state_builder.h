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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PACKET_SEQUENCE_STATE_BUILDER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PACKET_SEQUENCE_STATE_BUILDER_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/trace_processor/ref_counted.h"
#include "src/trace_processor/importers/common/types.h"
#include "src/trace_processor/importers/proto/incremental_state.h"
#include "src/trace_processor/importers/proto/packet_sequence_state_generation.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/interned_message_view.h"

namespace perfetto {
namespace trace_processor {

class PacketSequenceStateBuilder {
 public:
  explicit PacketSequenceStateBuilder(TraceProcessorContext* context) {
    incremental_state_ = IncrementalState::CreateFirst(context);
    generation_ = PacketSequenceStateGeneration::Create(incremental_state_);
  }

  // Intern a message into the current generation.
  void InternMessage(uint32_t field_id, TraceBlobView message) {
    incremental_state_->InternMessage(field_id, std::move(message));
  }

  // Set the trace packet defaults for the current generation. If the current
  // generation already has defaults set, starts a new generation without
  // invalidating other incremental state (such as interned data).
  void UpdateTracePacketDefaults(TraceBlobView defaults) {
    generation_ = PacketSequenceStateGeneration::CreateForNewDefaults(
        *generation_, std::move(defaults));
  }

  void OnPacketLoss() {
    incremental_state_ = incremental_state_->OnPacketLoss();
    generation_ = PacketSequenceStateGeneration::Create(incremental_state_);
    packet_loss_ = true;
  }

  // Starts a new generation with clean-slate incremental state and defaults.
  void OnIncrementalStateCleared() {
    packet_loss_ = false;
    incremental_state_ = incremental_state_->OnIncrementalStateCleared();
    generation_ = PacketSequenceStateGeneration::Create(incremental_state_);
  }

  bool IsIncrementalStateValid() const { return !packet_loss_; }

  // Returns a ref-counted ptr to the current generation.
  RefPtr<PacketSequenceStateGeneration> current_generation() const {
    return generation_;
  }

 private:
  // If true, incremental state on the sequence is considered invalid until we
  // see the next packet with incremental_state_cleared. We assume that we
  // missed some packets at the beginning of the trace.
  bool packet_loss_ = true;

  RefPtr<IncrementalState> incremental_state_;
  RefPtr<PacketSequenceStateGeneration> generation_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PROTO_PACKET_SEQUENCE_STATE_BUILDER_H_
