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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CONTEXT_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CONTEXT_H_

#include "perfetto/protozero/message_handle.h"
#include "perfetto/tracing/internal/track_event_internal.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {
namespace internal {
class TrackEventInternal;
}

// Allows adding custom arguments into track events. Example:
//
//   TRACE_EVENT_BEGIN("category", "Title",
//                     [](perfetto::TrackEventContext ctx) {
//                       auto* dbg = ctx.track_event()->add_debug_annotations();
//                       dbg->set_name("name");
//                       dbg->set_int_value(1234);
//                     });
//
class TrackEventContext {
 public:
  static constexpr size_t kMaxInternedDataPerTracePoint = 8;

  TrackEventContext(TrackEventContext&&) = default;
  ~TrackEventContext();

  protos::pbzero::TrackEvent* track_event() const { return track_event_; }

 private:
  template <typename, size_t, typename, typename>
  friend class TrackEventInternedData;
  friend class internal::TrackEventInternal;

  using TracePacketHandle =
      ::protozero::MessageHandle<protos::pbzero::TracePacket>;

  TrackEventContext(TracePacketHandle, internal::TrackEventIncrementalState*);
  TrackEventContext(const TrackEventContext&) = delete;

  // Used by TrackEventInternedData for looking up interned data.
  template <typename T>
  T* GetInternedData(size_t field_number) {
    return incremental_state_->GetInternedData<T>(field_number);
  }

  // Used by TrackEventInternedData to commit newly seen interned data.
  using InternedDataWriter = std::function<void(protos::pbzero::InternedData*)>;
  void AddInternedData(InternedDataWriter);

  TracePacketHandle trace_packet_;
  protos::pbzero::TrackEvent* track_event_;
  internal::TrackEventIncrementalState* incremental_state_;

  // The list of newly seen incremental data for this trace point. The
  // incremental data will be flushed into the trace when the track event is
  // finalized.
  size_t new_interned_data_count_ = {};
  std::array<InternedDataWriter, kMaxInternedDataPerTracePoint>
      new_interned_data_;
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_CONTEXT_H_
