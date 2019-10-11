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

#include "perfetto/base/time.h"
#include "perfetto/tracing/internal/track_event_data_source.h"
#include "perfetto/tracing/internal/track_event_macros.h"
#include "perfetto/tracing/track_event_category_registry.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

// This file contains a set of macros designed for instrumenting applications
// with track event trace points. While the underlying TrackEvent API can also
// be used directly, doing so efficiently requires some care (e.g., to avoid
// evaluating arguments while tracing is disabled). These types of optimizations
// are abstracted away by the macros below.

// Initializes the track event data source with the categories from the
// current category namespace. This should be called once for each category
// registry. See PERFETTO_DEFINE_CATEGORIES.
#define PERFETTO_TRACK_EVENT_REGISTER() \
  ::perfetto::TrackEvent::Register(     \
      &::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry)

// Begin a thread-scoped slice under |category| with the title |name|. Both
// strings must be static constants. The track event is only recorded if
// |category| is enabled for a tracing session.
#define TRACE_EVENT_BEGIN(category, name) \
  PERFETTO_INTERNAL_TRACK_EVENT(          \
      category, name,                     \
      ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN)

// End a thread-scoped slice under |category|.
#define TRACE_EVENT_END(category) \
  PERFETTO_INTERNAL_TRACK_EVENT(  \
      category, nullptr,          \
      ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_END)

// TODO(skyostil): Add arguments.
// TODO(skyostil): Add scoped events.
// TODO(skyostil): Add async events.
// TODO(skyostil): Add flow events.
// TODO(skyostil): Add instant events.
// TODO(skyostil): Add counters.

namespace perfetto {

// Track events are time-based markers that an application can use to construct
// a timeline of its operation.
class TrackEvent {
 public:
  // Initializes the track event data source with |category_registry| defining
  // the list of track event categories. Must be called before any other method
  // on this class. Can be called multiple times to extend the set of registered
  // categories. See PERFETTO_TRACK_EVENT_INITIALIZE.
  static void Register(
      const internal::TrackEventCategoryRegistry* category_registry);

  // Returns the current tracing clock in nanoseconds.
  static uint64_t GetTimeNs() {
    // TODO(skyostil): Consider using boot time where available.
    return static_cast<uint64_t>(perfetto::base::GetWallTimeNs().count());
  }

  static void Flush() {
    internal::TrackEventDataSource::Trace(
        [&](internal::TrackEventDataSource::TraceContext ctx) { ctx.Flush(); });
  }
};

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_
