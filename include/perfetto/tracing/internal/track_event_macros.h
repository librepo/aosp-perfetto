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
// We try to ensure ~zero overhead for the trace point when
//
//   1) tracing is disabled, or
//
//   2) tracing is enabled but the given category is disabled.
//
// This is achieved by having a global 1:1 bloom filter which keeps track of all
// categories that are enabled across all registries and tracing sessions. The
// trace point first checks if any track event data source instance is active,
// and after that we compare the category index against the global approximate
// category state. This way we only perform one load when tracing is disabled
// and two loads if tracing is enabled but the category is disabled.
//
// In order to guarantee correctness w.r.t, the set of enabled categories, we
// perform a final check inside the tracing lambda to see if a category is
// active for each data source instance.
#define PERFETTO_INTERNAL_TRACK_EVENT(category, event_name, event_phase)       \
  ::perfetto::internal::TrackEventDataSource::Trace(                           \
      [&](::perfetto::internal::TrackEventDataSource::TraceContext ctx) {      \
        constexpr auto& kCategoryRegistry =                                    \
            ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry;          \
        constexpr auto kCategoryIndex = PERFETTO_CATEGORY_INDEX(category);     \
        /* The filter function below may give false positives. Check the */    \
        /* actual state of the category to make sure. */                       \
        if (PERFETTO_UNLIKELY(!kCategoryRegistry.IsCategoryEnabled(            \
                ctx.internal_instance_index(), kCategoryIndex))) {             \
          return;                                                              \
        }                                                                      \
        /* TODO(skyostil): Intern categories at compile time. */               \
        ::perfetto::internal::TrackEventDataSource::WriteEvent(                \
            std::move(ctx),                                                    \
            kCategoryRegistry.GetCategory(kCategoryIndex)->name, event_name,   \
            ::perfetto::protos::pbzero::TrackEvent::event_phase);              \
      }, /* An early-out filter that rejects disabled tracing categories after \
            we've determined tracing to be enabled but before the trace writer \
            has been prepared. */                                              \
      [] {                                                                     \
        return ::perfetto::internal::TrackEventCategoryRegistry::              \
            IsCategoryMaybeEnabled(PERFETTO_CATEGORY_INDEX(category));         \
      })

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_MACROS_H_
