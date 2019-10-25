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

#ifndef INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_INTERNAL_H_
#define INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_INTERNAL_H_

#include "perfetto/protozero/message_handle.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

#include <unordered_map>

namespace perfetto {
class DataSourceConfig;

struct TrackEventCustomIncrementalState {
  virtual ~TrackEventCustomIncrementalState();
};

class TrackEventContext;

using TraceArgumentFunction = std::function<void(TrackEventContext*)>;

namespace internal {
class TrackEventCategoryRegistry;

struct TrackEventIncrementalState {
  static constexpr size_t kMaxCustomIncrementalState = 8;

  bool was_cleared = true;

  // Interned data.
  // TODO(skyostil): Replace this with something more clever that supports
  // dynamic strings too.
  std::unordered_map<const char*, uint64_t> event_names;
  std::unordered_map<const char*, uint64_t> categories;

  std::array<std::pair<const char*, TrackEventCustomIncrementalState*>,
             kMaxCustomIncrementalState>
      custom_state = {};

  std::vector<std::unique_ptr<TrackEventCustomIncrementalState>>
      unique_custom_state = {};
};

class TrackEventTraceContext {
 public:
  using TracePacketHandle =
      ::protozero::MessageHandle<::perfetto::protos::pbzero::TracePacket>;
  using TracePacketCreator = std::function<TracePacketHandle()>;

  TrackEventTraceContext(TrackEventIncrementalState* incremental_state,
                         TracePacketCreator new_trace_packet);

  TrackEventIncrementalState* incremental_state() const {
    return incremental_state_;
  }

  TracePacketHandle NewTracePacket();

 private:
  TrackEventIncrementalState* incremental_state_;
  TracePacketCreator new_trace_packet_;
};

// The backend portion of the track event trace point implemention. Outlined to
// a separate .cc file so it can be shared by different track event category
// namespaces.
class TrackEventInternal {
 public:
  static void Initialize();

  static void EnableTracing(const TrackEventCategoryRegistry& registry,
                            const DataSourceConfig& config,
                            uint32_t instance_index);
  static void DisableTracing(const TrackEventCategoryRegistry& registry,
                             uint32_t instance_index);

  static void WriteEvent(TrackEventTraceContext*,
                         const char* category,
                         const char* name,
                         perfetto::protos::pbzero::TrackEvent::Type,
                         TraceArgumentFunction trace_arg_function = {});
};

}  // namespace internal

// FIXME: Where should these go?
class TrackEventContext {
 public:
  TrackEventContext(protozero::MessageHandle<protos::pbzero::TracePacket>*,
                    internal::TrackEventIncrementalState*);

  protos::pbzero::TrackEvent* track_event();
  protos::pbzero::InternedData* interned_data();

  template <typename T>
  T* GetIncrementalState(const char* key) {
    // Fast path: compare key addresses directly.
    for (const auto& entry : incremental_state_->custom_state) {
      if (entry.first == key)
        return reinterpret_cast<T*>(entry.second);
    }
    // No match -- add a new entry for this key.
    T* value = nullptr;
    for (auto& entry : incremental_state_->custom_state) {
      if (!entry.first) {
        if (!value) {
          incremental_state_->unique_custom_state.emplace_back(
              (value = new T()));
        }
        entry.first = key;
        return reinterpret_cast<T*>((entry.second = value));
      } else if (!strcmp(entry.first, key)) {
        // If another key's value matches this one, refer to that value
        // directly.
        value = reinterpret_cast<T*>(entry.second);
      }
    }
    // Out of space in the incremental state table.
    PERFETTO_CHECK(false);
  }

 private:
  protozero::MessageHandle<protos::pbzero::TracePacket>* trace_packet_;
  internal::TrackEventIncrementalState* incremental_state_;
  protos::pbzero::TrackEvent* track_event_{};
  protos::pbzero::InternedData* interned_data_{};
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_INTERNAL_H_
