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

#include "src/trace_processor/importers/proto/track_event_sequence_state.h"
#include "src/trace_processor/importers/common/types.h"

namespace perfetto {
namespace trace_processor {

void TrackEventSequenceState::SetThreadDescriptor(
    const protos::pbzero::ThreadDescriptor::Decoder& decoder) {
  pid_tid_ = {static_cast<uint32_t>(decoder.pid()),
              static_cast<uint32_t>(decoder.tid())};
  timestamps_valid_ = true;
  timestamp_ns_ = decoder.reference_timestamp_us() * 1000;
  thread_timestamp_ns_ = decoder.reference_thread_time_us() * 1000;
  thread_instruction_count_ = decoder.reference_thread_instruction_count();
}

}  // namespace trace_processor
}  // namespace perfetto
