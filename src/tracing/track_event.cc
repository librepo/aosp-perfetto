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
    : trace_packet_(trace_packet), incremental_state_(incremental_state) {}

TrackEventContext::~TrackEventContext() {
  if (interned_data_writers_.empty())
    return;
  auto interned_data = this->interned_data();
  for (const auto& writer : interned_data_writers_)
    writer(interned_data);
}

protos::pbzero::TrackEvent* TrackEventContext::track_event() {
  if (!track_event_)
    track_event_ = (*trace_packet_)->set_track_event();
  return track_event_;
}

protos::pbzero::InternedData* TrackEventContext::interned_data() {
  // FIXME: Don't allow direct access to this anymore.
  if (!interned_data_)
    interned_data_ = (*trace_packet_)->set_interned_data();
  return interned_data_;
}

void TrackEventContext::AddInternedData(InternedDataWriter writer) {
  interned_data_writers_.emplace_back(std::move(writer));
}

}  // namespace perfetto
