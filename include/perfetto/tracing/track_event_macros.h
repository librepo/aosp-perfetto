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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_MACROS_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_MACROS_H_

#include "perfetto/base/compiler.h"
#include "perfetto/tracing/internal/track_event_data_source.h"
#include "perfetto/tracing/track_event_category.h"

// Tracing
// TODO: Scoping.
// TODO: Thread-safe enable/disable
#define TRACE_EVENT_BEGIN(category, name)                            \
  do {                                                               \
    if (PERFETTO_CATEGORY_ENABLED(category)) {                       \
      ::perfetto::internal::TrackEventDataSource::WriteEvent(        \
          category, name,                                            \
          ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN); \
    }                                                                \
  } while (false)

#define TRACE_EVENT_END(category)                                  \
  do {                                                             \
    if (PERFETTO_CATEGORY_ENABLED(category)) {                     \
      ::perfetto::internal::TrackEventDataSource::WriteEvent(      \
          category, nullptr,                                       \
          ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_END); \
    }                                                              \
  } while (false)

// Internal helpers macros.
#define PERFETTO_INTERNAL_JOIN(a, b) a##b
#define PERFETTO_INTERNAL_JOIN2(a, b) PERFETTO_INTERNAL_JOIN(a, b)
#define PERFETTO_INTERNAL_UNIQUE(name) PERFETTO_INTERNAL_JOIN2(name, __LINE__)

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_MACROS_H_
