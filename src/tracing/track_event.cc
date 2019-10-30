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

#include "perfetto/tracing/track_event.h"

#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"

namespace perfetto {

TrackEventContext::TrackEventContext(
    protozero::MessageHandle<protos::pbzero::TracePacket>* trace_packet,
    internal::TrackEventIncrementalState* incremental_state)
    : trace_packet_(trace_packet),
      incremental_state_(incremental_state),
      track_event_((*trace_packet_)->set_track_event()) {}

TrackEventContext::~TrackEventContext() {
  if (PERFETTO_LIKELY(!new_interned_data_count_))
    return;
  auto interned_data = (*trace_packet_)->set_interned_data();
  for (size_t i = 0; i < new_interned_data_count_; i++)
    new_interned_data_[i](interned_data);
}

protos::pbzero::TrackEvent* TrackEventContext::track_event() {
  return track_event_;
}

void TrackEventContext::AddInternedData(InternedDataWriter writer) {
  PERFETTO_DCHECK(new_interned_data_count_ < kMaxInternedDataPerTracePoint);
  new_interned_data_[new_interned_data_count_++] = std::move(writer);
}

}  // namespace perfetto
