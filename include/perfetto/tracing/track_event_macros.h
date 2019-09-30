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

// Category registration
// TODO: Namespacing
#define PERFETTO_DEFINE_CATEGORIES(...)                                \
  constexpr ::perfetto::internal::TrackEventCategory kCategories[] = { \
      __VA_ARGS__};                                                    \
  constexpr size_t kCategoryCount =                                    \
      sizeof(kCategories) / sizeof(kCategories[0]);                    \
  using CategoryStates = std::bitset<kCategoryCount>;                  \
  extern CategoryStates g_category_states;

#define PERFETTO_DECLARE_CATEGORIES() CategoryStates g_category_states;

#define JOIN(a, b) a##b
#define JOIN2(a, b) JOIN(a, b)
#define UNIQ(name) JOIN2(name, __LINE__)

// Tracing
// TODO: Scoping.
#define TRACE_EVENT_BEGIN(category, name)                            \
  do {                                                               \
    constexpr size_t UNIQ(cat_index) =                               \
        ::perfetto::internal::TrackEventCategory::Find(              \
            kCategories, kCategoryCount, category);                  \
    if (PERFETTO_UNLIKELY(g_category_states[UNIQ(cat_index)])) {     \
      ::perfetto::internal::TrackEventDataSource::WriteEvent(        \
          category, name,                                            \
          ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN); \
    }                                                                \
  } while (false)

#define TRACE_EVENT_END(category)                                  \
  do {                                                             \
    constexpr size_t UNIQ(cat_index) =                             \
        ::perfetto::internal::TrackEventCategory::Find(            \
            kCategories, kCategoryCount, category);                \
    if (PERFETTO_UNLIKELY(g_category_states[UNIQ(cat_index)])) {   \
      ::perfetto::internal::TrackEventDataSource::WriteEvent(      \
          category, nullptr,                                       \
          ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_END); \
    }                                                              \
  } while (false)

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_MACROS_H_
