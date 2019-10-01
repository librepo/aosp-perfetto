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

#include <bitset>

// Each compilation unit can be in exactly one trace category namespace,
// allowing the overall program to use multiple category lists if necessary. Use
// this macro to select the namespace for the current compilation unit.
#ifndef PERFETTO_CATEGORY_NAMESPACE
#define PERFETTO_CATEGORY_NAMESPACE perfetto
#endif

// Register the set of available categories by passing a list of statically
// allocated strings to this macro.
#define PERFETTO_DEFINE_CATEGORIES(...)                                        \
  namespace PERFETTO_CATEGORY_NAMESPACE {                                      \
  constexpr ::perfetto::internal::TrackEventCategory kPerfettoCategories[] = { \
      __VA_ARGS__};                                                            \
  constexpr size_t kPerfettoCategoryCount =                                    \
      sizeof(kPerfettoCategories) / sizeof(kPerfettoCategories[0]);            \
  using CategoryStates = std::bitset<kPerfettoCategoryCount>;                  \
  extern CategoryStates g_perfetto_category_states;                            \
  }  // namespace PERFETTO_CATEGORY_NAMESPACE

// Allocate storage for each category by using this macro once per category
// namespace.
#define PERFETTO_DECLARE_CATEGORIES()        \
  namespace PERFETTO_CATEGORY_NAMESPACE {    \
  CategoryStates g_perfetto_category_states; \
  }  // namespace PERFETTO_CATEGORY_NAMESPACE

#define PERFETTO_JOIN(a, b) a##b
#define PERFETTO_JOIN2(a, b) PERFETTO_JOIN(a, b)
#define PERFETTO_UNIQUE(name) PERFETTO_JOIN2(name, __LINE__)

#define PERFETTO_CATEGORY_ENABLED(category)                          \
  PERFETTO_UNLIKELY(                                                 \
      ::PERFETTO_CATEGORY_NAMESPACE::g_perfetto_category_states      \
          [::perfetto::internal::TrackEventCategory::Find(           \
              ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategories,    \
              ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryCount, \
              category)])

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

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_MACROS_H_
