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

// Defines data structures for backing a category registry.
//
// Each category has one enabled/disabled bit per possible data source instance.
// The bits are packed, i.e., each byte holds the state for instances. To
// improve cache locality, the bits for each instance are stored separately from
// the names of the categories:
//
//   byte 0                      byte 1
//   (inst0, inst1, ..., inst7), (inst0, inst1, ..., inst7)
//
#define PERFETTO_INTERNAL_DECLARE_CATEGORIES(...)                              \
  constexpr ::perfetto::internal::TrackEventCategory kPerfettoCategories[] = { \
      __VA_ARGS__};                                                            \
  constexpr size_t kPerfettoCategoryCount =                                    \
      sizeof(kPerfettoCategories) / sizeof(kPerfettoCategories[0]);            \
  /* The per-instance enable/disable state per category */                     \
  extern std::atomic<uint8_t>                                                  \
      g_perfetto_category_state_storage[kPerfettoCategoryCount];               \
  constexpr ::perfetto::internal::TrackEventCategoryRegistry                   \
      kPerfettoCategoryRegistry(kPerfettoCategoryCount,                        \
                                &kPerfettoCategories[0],                       \
                                &g_perfetto_category_state_storage[0])

// In a .cc file, declares storage for each category's runtime state.
#define PERFETTO_INTERNAL_CATEGORY_STORAGE() \
  std::atomic<uint8_t> g_perfetto_category_state_storage[kPerfettoCategoryCount]

// Defines the TrackEvent data source for the current track event namespace.
#define PERFETTO_INTERNAL_DECLARE_TRACK_EVENT_DATA_SOURCE()            \
  struct TrackEvent : public perfetto::internal::TrackEventDataSource< \
                          TrackEvent, &kPerfettoCategoryRegistry> {    \
    static bool Register() {                                           \
      return ::perfetto::internal::RegisterTrackEventDataSource<       \
          perfetto::internal::TrackEventDataSource<                    \
              TrackEvent, &kPerfettoCategoryRegistry>>();              \
    }                                                                  \
  }

// At compile time, turns a category name represented by a static string into an
// index into the current category registry. A build error will be generated if
// the category hasn't been registered. See PERFETTO_DEFINE_CATEGORIES.
#define PERFETTO_GET_CATEGORY_INDEX(category)                           \
  ::perfetto::internal::TrackEventCategoryRegistry::Validate<           \
      ::PERFETTO_TRACK_EVENT_NAMESPACE::kPerfettoCategoryRegistry.Find( \
          category)>()

// Efficiently determines whether tracing is enabled for the given category, and
// if so, emits one trace event with the given arguments.
#define PERFETTO_INTERNAL_TRACK_EVENT(category, ...)                    \
  ::PERFETTO_TRACK_EVENT_NAMESPACE::TrackEvent::CallIfCategoryEnabled<  \
      PERFETTO_GET_CATEGORY_INDEX(category)>([&](uint32_t instances) {  \
    ::PERFETTO_TRACK_EVENT_NAMESPACE::TrackEvent::TraceForCategory<     \
        PERFETTO_GET_CATEGORY_INDEX(category)>(instances, __VA_ARGS__); \
  })

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_MACROS_H_
