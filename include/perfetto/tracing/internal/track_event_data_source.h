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

#ifndef INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_DATA_SOURCE_H_
#define INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_DATA_SOURCE_H_

#include "perfetto/tracing/data_source.h"
#include "perfetto/tracing/track_event_category_registry.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

#include "perfetto/base/compiler.h"

#include <unordered_map>

namespace perfetto {
class TrackEvent;

namespace internal {

struct TrackEventIncrementalState {
  bool was_cleared = true;

  // Interned data.
  // TODO(skyostil): Replace this with something more clever that supports
  // dynamic strings too.
  std::unordered_map<const char*, uint64_t> event_names;
  std::unordered_map<const char*, uint64_t> categories;
};

class TrackEventDataSource
    : public DataSource<TrackEventDataSource, TrackEventIncrementalState> {
 public:
  void OnSetup(const SetupArgs&) override;
  void OnStart(const StartArgs&) override {}
  void OnStop(const StopArgs&) override;

  /*template <const TrackEventCategoryRegistry* Registry, size_t CategoryIndex>
  static void TraceWithCategory(const char* event_name,
                                perfetto::protos::pbzero::TrackEvent::Type type)
      PERFETTO_ALWAYS_INLINE {
    // TODO: Abstract this check away.
    auto valid_instances = Registry->GetCategoryState(CategoryIndex)
                               ->load(std::memory_order_relaxed);
    if (PERFETTO_UNLIKELY(valid_instances)) {
      WriteEventWithCategory<Registry, CategoryIndex>(valid_instances,
                                                      event_name, type);
    }
  }*/

  // This is the inlined entrypoint for all track event trace points. It tries
  // to be as lightweight as possible in terms of instructions and aims to
  // compile down to an unlikely conditional jump to the actual trace writer
  // code.
  template <const TrackEventCategoryRegistry* Registry,
            size_t CategoryIndex,
            typename Lambda>
  static void TraceWithCategory(Lambda tracing_fn) PERFETTO_ALWAYS_INLINE {
    // TODO: Abstract this check away.
    auto valid_instances = Registry->GetCategoryState(CategoryIndex)
                               ->load(std::memory_order_relaxed);
    if (PERFETTO_UNLIKELY(valid_instances)) {
      // TODO: Magic goes here.
      tracing_fn(valid_instances);
    }
  }

  // Outlined to reduce binary size.
  template <const TrackEventCategoryRegistry* Registry, size_t CategoryIndex>
  static void WriteEventWithCategory(
      uint32_t valid_instances,
      const char* event_name,
      perfetto::protos::pbzero::TrackEvent::Type type) PERFETTO_NO_INLINE {
    PERFETTO_DCHECK(valid_instances);
    Trace<std::atomic<uint8_t>, GetCategoryState<Registry, CategoryIndex>>(
        [&](TraceContext ctx) {
          /* TODO(skyostil): Intern categories at compile time. */
          WriteEvent(std::move(ctx), Registry->GetCategory(CategoryIndex)->name,
                     event_name, type);
        },
        valid_instances);
  }

 private:
  template <const TrackEventCategoryRegistry* Registry, size_t CategoryIndex>
  static std::atomic<uint8_t>* GetCategoryState() {
    return Registry->GetCategoryState(CategoryIndex);
  }

  static void WriteEvent(internal::TrackEventDataSource::TraceContext ctx,
                         const char* category,
                         const char* name,
                         perfetto::protos::pbzero::TrackEvent::Type type);
  static void WriteSequenceDescriptors(
      internal::TrackEventDataSource::TraceContext*,
      uint64_t timestamp);
};

}  // namespace internal

}  // namespace perfetto

PERFETTO_DECLARE_DATA_SOURCE_STATIC_MEMBERS(
    perfetto::internal::TrackEventDataSource,
    perfetto::internal::TrackEventIncrementalState);

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_DATA_SOURCE_H_
