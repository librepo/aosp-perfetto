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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_

#include "perfetto/trace/track_event/track_event.pbzero.h"
#include "perfetto/tracing/data_source.h"

#include <unordered_map>

namespace perfetto {
class TrackEvent;

namespace internal {

struct TrackEventIncrementalState {
  bool was_cleared = true;

  // Interned data.
  // TODO(skyostil): Replace this with something more clever that supports
  // dynamic strings too.
  std::unordered_map<const char*, uint64_t> legacy_event_names;
  std::unordered_map<const char*, uint64_t> categories;
};

class TrackEventDataSource
    : public DataSource<TrackEventDataSource, TrackEventIncrementalState> {
 public:
  void OnSetup(const SetupArgs&) override;
  void OnStart(const StartArgs&) override;
  void OnStop(const StopArgs&) override;

 private:
  friend class perfetto::TrackEvent;

  inline static void WriteEvent(
      const char* category,
      const char* name,
      perfetto::protos::pbzero::TrackEvent::Type type) {
    Trace([&](TraceContext ctx) {
      WriteEventImpl(std::move(ctx), category, name, type);
    });
  }

  // Outlined to reduce binary size.
  static void WriteEventImpl(TraceContext ctx,
                             const char* category,
                             const char* name,
                             perfetto::protos::pbzero::TrackEvent::Type type);

  static void WriteSequenceDescriptors(
      internal::TrackEventDataSource::TraceContext*,
      uint64_t timestamp);
};

}  // namespace internal

// Track events are time-based markers that an application can use to construct
// a timeline of its operation.
class TrackEvent {
 public:
  // Initializes the track event data source. Must be called before any other
  // method on this class.
  static void Register();

  // Returns the current tracing clock in nanoseconds.
  static uint64_t GetTimeNs();

  // Begin a slice on the current thread. |category| and |name| are free-form
  // strings that describe the event. Both |category| and |name| must be
  // statically allocated.
  static inline void Begin(const char* category, const char* name) {
    internal::TrackEventDataSource::WriteEvent(
        category, name, perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN);
  }

  // End a slice on the current thread.
  static inline void End(const char* category) {
    internal::TrackEventDataSource::WriteEvent(
        category, nullptr,
        perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_END);
  }

  // TODO(skyostil): Add per-category enable/disable.
  // TODO(skyostil): Add arguments.
  // TODO(skyostil): Add scoped events.
  // TODO(skyostil): Add async events.
  // TODO(skyostil): Add flow events.
  // TODO(skyostil): Add instant events.
  // TODO(skyostil): Add counters.

  static void Flush() {
    internal::TrackEventDataSource::Trace(
        [&](internal::TrackEventDataSource::TraceContext ctx) { ctx.Flush(); });
  }
};

}  // namespace perfetto

PERFETTO_DECLARE_DATA_SOURCE_STATIC_MEMBERS(
    perfetto::internal::TrackEventDataSource,
    perfetto::internal::TrackEventIncrementalState);

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_
