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

#define PERFETTO_INTERNAL_CATEGORY_TAG(category)             \
  &::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry, \
      PERFETTO_GET_CATEGORY_INDEX(category)

// Efficiently determines whether tracing is enabled for the given category, and
// if so, emits one trace event with the given arguments.
#define PERFETTO_INTERNAL_TRACK_EVENT(category, ...)                        \
  ::perfetto::internal::TrackEventDataSource::IfCategoryEnabled<            \
      PERFETTO_INTERNAL_CATEGORY_TAG(category)>(                            \
      [&](::perfetto::internal::TrackEventDataSource::Cookie cookie) {      \
        ::perfetto::internal::TrackEventDataSource::TraceForCategory<       \
            PERFETTO_INTERNAL_CATEGORY_TAG(category)>(cookie, __VA_ARGS__); \
      })

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_MACROS_H_
