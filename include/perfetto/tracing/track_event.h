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
//
// ================
// Quickstart guide
// ================
//
//   To add track events to your application, first define your categories in,
//   e.g., in my_tracing.h:
//
//       PERFETTO_DEFINE_CATEGORIES(
//           PERFETTO_CATEGORY(base),
//           PERFETTO_CATEGORY(v8),
//           PERFETTO_CATEGORY(cc));
//
//   Then in a single .cc file, e.g., my_tracing.cc:
//
//       #include "my_tracing.h"
//       PERFETTO_TRACK_EVENT_STATIC_STORAGE();
//
//   Finally, register track events at startup, after which you can record
//   events with the TRACE_EVENT macros:
//
//       #include "my_tracing.h"
//
//       int main() {
//         perfetto::TrackEvent::Register();
//         TRACK_EVENT_BEGIN("category", "MyEvent");
//         TRACK_EVENT_END("category");
//         ...
//       }

// Each compilation unit can be in exactly one track event namespace,
// allowing the overall program to use multiple track event data sources and
// category lists if necessary. Use this macro to select the namespace for the
// current compilation unit.
#ifndef PERFETTO_TRACK_EVENT_NAMESPACE
#define PERFETTO_TRACK_EVENT_NAMESPACE perfetto
#endif

// A name for a single category. Wrapped in a macro in case we need to introduce
// more fields in the future.
#define PERFETTO_CATEGORY(name) \
  { #name }

// Register the set of available categories by passing a list categories to this
// macro: PERFETTO_CATEGORY(cat1), PERFETTO_CATEGORY(cat2), ...
#define PERFETTO_DEFINE_CATEGORIES(...)                                        \
  namespace PERFETTO_TRACK_EVENT_NAMESPACE {                                   \
  /* The list of category names */                                             \
                                                                               \
  /* Each category has one enabled/disabled bit per possible data source */    \
  /* instance. The bits are packed, i.e., each byte holds the state for */     \
  /* instances. To improve cache locality, the bits for each instance are */   \
  /* stored separately from the names of the categories: */                    \
                                                                               \
  /*   byte 0                      byte 1 */                                   \
  /*   (inst0, inst1, ..., inst7), (inst0, inst1, ..., inst7) */               \
                                                                               \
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
                                &g_perfetto_category_state_storage[0]);        \
  /* The track event data source for this set of categories */                 \
  struct TrackEvent                                                            \
      : public perfetto::internal::                                            \
            TrackEventDataSource<TrackEvent, &kPerfettoCategoryRegistry> {     \
    static bool Register() {                                                   \
      return ::perfetto::internal::RegisterTrackEventDataSource<               \
          perfetto::internal::TrackEventDataSource<                            \
              TrackEvent, &kPerfettoCategoryRegistry>>();                      \
    }                                                                          \
  };                                                                           \
  }  // namespace PERFETTO_TRACK_EVENT_NAMESPACE

// Allocate storage for each category by using this macro once per category
// namespace.
#define PERFETTO_TRACK_EVENT_STATIC_STORAGE()                    \
  namespace PERFETTO_TRACK_EVENT_NAMESPACE {                     \
  std::atomic<uint8_t>                                           \
      g_perfetto_category_state_storage[kPerfettoCategoryCount]; \
  }  // namespace PERFETTO_TRACK_EVENT_NAMESPACE

// At compile time, turns a category name represented by a static string into an
// index into the current category registry. A build error will be generated if
// the category hasn't been registered. See PERFETTO_DEFINE_CATEGORIES.
#define PERFETTO_GET_CATEGORY_INDEX(category)                           \
  ::perfetto::internal::TrackEventCategoryRegistry::Validate<           \
      ::PERFETTO_TRACK_EVENT_NAMESPACE::kPerfettoCategoryRegistry.Find( \
          category)>()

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

// PERFETTO_DEFINE_CATEGORIES(PERFETTO_CATEGORY(cat1), PERFETTO_CATEGORY(cat2))

/*
PERFETTO_DECLARE_DATA_SOURCE_STATIC_MEMBERS(
    perfetto::internal::TrackEventDataSource<
        ::PERFETTO_TRACK_EVENT_NAMESPACE::TrackEvent,
        &::PERFETTO_TRACK_EVENT_NAMESPACE::kPerfettoCategoryRegistry>,
    perfetto::internal::TrackEventIncrementalState);
*/

#if 0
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
};
#endif

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_H_
