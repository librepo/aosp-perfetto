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

// This file contains a set of macros designed for instrumenting applications
// with track event trace points. While the underlying TrackEvent API can also
// be used directly, doing so efficiently requires some care (e.g., to avoid
// evaluating arguments with tracing is disabled). These types of optimizations
// are abstracted away be the macros below.

#include "perfetto/base/compiler.h"
#include "perfetto/tracing/internal/track_event_data_source.h"
#include "perfetto/tracing/track_event_category.h"

// At compile time, turns a category name represented by a static string into an
// index into the current category registry. An build error will be generated if
// the category hasn't been registered. See PERFETTO_DEFINE_CATEGORIES.
#define PERFETTO_CATEGORY_INDEX(category)                            \
  ::perfetto::TrackEventCategoryRegistry::Validate<                  \
      ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry.Find( \
          category)>()

// Emits one trace event if tracing and the given category are enabled.
// Both |category| and |event_name| must be strings with static lifetime.
//
// This trace point tries to have ~zero overhead when 1) tracing is disabled or
// 2) tracing is enabled but the given category is disabled. This is achieved by
// combining the check for whether tracing is enabled with a check against the
// set of enabled categories by setting a trace point filter (see
// DataSource::SetTracePointFilterBits).
//
// Each bit in the filter corresponds to the index of a (process-wide) enabled
// category. Because the size of the trace point filter is limited, currently
// only the first 24 categories can be quickly rejected like this; the exact set
// of enabled categories will be checked again inside the trace point.
#define PERFETTO_INTERNAL_TRACK_EVENT(category, event_name, event_phase)     \
  ::perfetto::internal::TrackEventDataSource::Trace(                         \
      [&](::perfetto::internal::TrackEventDataSource::TraceContext ctx) {    \
        constexpr auto& kCategoryRegistry =                                  \
            ::PERFETTO_CATEGORY_NAMESPACE::kPerfettoCategoryRegistry;        \
        constexpr auto kCategoryIndex = PERFETTO_CATEGORY_INDEX(category);   \
        if (PERFETTO_UNLIKELY(!kCategoryRegistry.IsEnabled(                  \
                ctx.instance_index(), kCategoryIndex))) {                    \
          return;                                                            \
        }                                                                    \
        /* TODO(skyostil): Intern categories at compile time. */             \
        ::perfetto::internal::TrackEventDataSource::WriteEventImpl(          \
            std::move(ctx),                                                  \
            kCategoryRegistry.GetCategory(kCategoryIndex)->name, event_name, \
            event_phase);                                                    \
      },                                                                     \
      ::perfetto::TrackEventCategoryRegistry::GetTracePointFilterCondition(  \
          PERFETTO_CATEGORY_INDEX(category)))

// Begin a slice under |category| with the title |name|. Both strings must be
// static constants.
#define TRACE_EVENT_BEGIN(category, name) \
  PERFETTO_INTERNAL_TRACK_EVENT(          \
      category, name,                     \
      ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_BEGIN)

// End a slice under |category|.
#define TRACE_EVENT_END(category) \
  PERFETTO_INTERNAL_TRACK_EVENT(  \
      category, nullptr,          \
      ::perfetto::protos::pbzero::TrackEvent::TYPE_SLICE_END)

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_MACROS_H_
