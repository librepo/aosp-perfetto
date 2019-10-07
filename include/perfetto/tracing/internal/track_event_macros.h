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
// Both |category| and |event_name| must be strings with static lifetime.
//
// We try to ensure ~zero overhead for the trace point when
//
//   1) tracing is disabled, or
//
//   2) tracing is enabled but the given category is disabled.
//
// This is achieved by encoding a subset of the enabled categories (ideally the
// most frequently hit ones) into the trace point filter state bits (see
// DataSource::SetTracePointFilterBits). The trace point can then both quickly
// reject disabled categories and check if tracing is enabled at the same time.
//
// Each bit in the filter corresponds to the index of a enabled category (across
// all data source instances). Because the size of the trace point filter is
// limited, currently only the first 24 categories can be quickly rejected like
// this. To guarantee correctness the exact set of enabled categories will be
// checked again inside the trace point.
#define PERFETTO_INTERNAL_TRACK_EVENT(category, event_name, event_phase)     \
  ::perfetto::internal::TrackEventDataSource::Trace(                         \
      [&](::perfetto::internal::TrackEventDataSource::TraceContext ctx) {    \
        constexpr auto& kCategoryRegistry =                                  \
            ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry;        \
        constexpr auto kCategoryIndex = PERFETTO_CATEGORY_INDEX(category);   \
        /* The filter function below may give false positives. Check the */  \
        /* actual state of the category to make sure. */                     \
        if (PERFETTO_UNLIKELY(!kCategoryRegistry.IsCategoryEnabled(          \
                ctx.instance_index(), kCategoryIndex))) {                    \
          return;                                                            \
        }                                                                    \
        /* TODO(skyostil): Intern categories at compile time. */             \
        ::perfetto::internal::TrackEventDataSource::WriteEvent(              \
            std::move(ctx),                                                  \
            kCategoryRegistry.GetCategory(kCategoryIndex)->name, event_name, \
            ::perfetto::protos::pbzero::TrackEvent::event_phase);            \
      }, /* A filter function for quickly rejecting disabled categories. */  \
      &::perfetto::TrackEventCategoryRegistry::IsTracePointMaybeEnabled<     \
          PERFETTO_CATEGORY_INDEX(category)>)

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_MACROS_H_
