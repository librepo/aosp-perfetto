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

#ifndef INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_MACROS_H_
#define INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_MACROS_H_

// This file contains underlying macros for the trace point track event
// implementation. Perfetto API users typically don't need to use anything here
// directly.

#include "perfetto/base/compiler.h"
#include "perfetto/tracing/internal/track_event_data_source.h"
#include "perfetto/tracing/track_event_category_registry.h"

// Emits one trace event if tracing and the given category are enabled.
// Both |category| and |event_name| must be strings with static lifetimes.
//
// To minimize the overhead of tracing when a given category is disabled, each
// category stores a status mask of each track event data source instances for
// which that category is enabled. We check this mask instead of the one shared
// status mask for the data source itself to avoid entering the trace point for
// disabled categories.
#define PERFETTO_INTERNAL_TRACK_EVENT2(category, event_name, event_phase)      \
  ::perfetto::internal::TrackEventDataSource::Trace(                           \
      [&](::perfetto::internal::TrackEventDataSource::TraceContext ctx) {      \
        /* TODO(skyostil): Intern categories at compile time. */               \
        /* TODO(skyostil): Specialize WriteEvent for each category? */         \
        ::perfetto::internal::TrackEventDataSource::WriteEvent(                \
            std::move(ctx), PERFETTO_GET_CATEGORY(category)->name, event_name, \
            ::perfetto::protos::pbzero::TrackEvent::event_phase);              \
      },                                                                       \
      PERFETTO_GET_CATEGORY_STATE(category))

#define PERFETTO_INTERNAL_TRACK_EVENT3(category, event_name, event_phase) \
  do {                                                                    \
    auto valid_instances = PERFETTO_GET_CATEGORY_STATE(category)->load(   \
        std::memory_order_relaxed);                                       \
    if (PERFETTO_UNLIKELY(valid_instances)) {                             \
      ::perfetto::internal::TrackEventDataSource::WriteEventForCategory<  \
          &::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry,      \
          PERFETTO_GET_CATEGORY_INDEX(category)>(                         \
          valid_instances, event_name,                                    \
          ::perfetto::protos::pbzero::TrackEvent::event_phase);           \
    }                                                                     \
  } while (false)

#define PERFETTO_INTERNAL_TRACK_EVENT4(category, event_name, event_phase) \
  ::perfetto::internal::TrackEventDataSource::TraceWithCategory<          \
      &::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry,          \
      PERFETTO_GET_CATEGORY_INDEX(category)>(                             \
      event_name, ::perfetto::protos::pbzero::TrackEvent::event_phase)

#define PERFETTO_CATEGORY_TAG(category)                      \
  &::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry, \
      PERFETTO_GET_CATEGORY_INDEX(category)

#define PERFETTO_INTERNAL_TRACK_EVENT(category, event_name, event_phase) \
  ::perfetto::internal::TrackEventDataSource::TraceWithCategory<         \
      PERFETTO_CATEGORY_TAG(category)>([&](uint32_t valid_instances) {   \
    ::perfetto::internal::TrackEventDataSource::WriteEventWithCategory<  \
        PERFETTO_CATEGORY_TAG(category)>(                                \
        valid_instances, event_name,                                     \
        ::perfetto::protos::pbzero::TrackEvent::event_phase);            \
  })

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_MACROS_H_
