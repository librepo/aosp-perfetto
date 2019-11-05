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

#ifndef INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_INTERNAL_H_
#define INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_INTERNAL_H_

#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/tracing/trace_writer_base.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"

#include <unordered_map>

// Only used to DCHECK that a one interned data field isn't accidentally shared
// by multiple TrackEventInternedData subclasses.
// TODO(skyostil): Add __FUNCSIG__ for MSVC.
#if PERFETTO_DCHECK_IS_ON() && defined(__GNUC__)
#define PERFETTO_INTERNAL_TYPE_IDENTIFIER __PRETTY_FUNCTION__
#else  // PERFETTO_DCHECK_IS_ON() && defined(__GNUC__)
#define PERFETTO_INTERNAL_TYPE_IDENTIFIER ""
#endif  // PERFETTO_DCHECK_IS_ON() && defined(__GNUC__)

namespace perfetto {
class DataSourceConfig;
class DataSourceDescriptor;
class TrackEventContext;

namespace internal {
class TrackEventCategoryRegistry;

class BaseTrackEventInternedData {
 public:
  virtual ~BaseTrackEventInternedData();

 private:
  friend class TrackEventIncrementalState;
#if PERFETTO_DCHECK_IS_ON()
  const char* type_id_ = nullptr;
#endif  // PERFETTO_DCHECK_IS_ON()
};

class TrackEventIncrementalState {
 public:
  static constexpr size_t kMaxInternedDataFields = 32;

  bool was_cleared = true;

  // A heap-allocated message for storing newly seen interned data. When a
  // track event wants to write new interned data into the trace, it is first
  // written into this message and then flushed to the real trace in
  // TrackEventContext. The message is cached here as a part of incremental
  // state so that we can reuse the underlying buffer allocation for
  // subsequently written interned data.
  protozero::HeapBuffered<protos::pbzero::InternedData> new_interned_data;

  template <typename T>
  T* GetInternedData(size_t field_number) {
    // Fast path: look for matching field number.
    for (const auto& entry : interned_data_) {
      if (entry.first == field_number) {
#if PERFETTO_DCHECK_IS_ON()
        if (strcmp(PERFETTO_INTERNAL_TYPE_IDENTIFIER, entry.second->type_id_)) {
          PERFETTO_FATAL(
              "Interned data accessed under different types! Previous type: "
              "%s. New type: %s.",
              entry.second->type_id_, PERFETTO_INTERNAL_TYPE_IDENTIFIER);
        }
#endif  // PERFETTO_DCHECK_IS_ON()
        return reinterpret_cast<T*>(entry.second.get());
      }
    }
    // No match -- add a new entry for this field.
    for (auto& entry : interned_data_) {
      if (!entry.first) {
        entry.first = field_number;
        entry.second.reset(new T());
#if PERFETTO_DCHECK_IS_ON()
        entry.second->type_id_ = PERFETTO_INTERNAL_TYPE_IDENTIFIER;
#endif  // PERFETTO_DCHECK_IS_ON()
        return reinterpret_cast<T*>(entry.second.get());
      }
    }
    // Out of space in the interned data table.
    PERFETTO_CHECK(false);
  }

 private:
  using InternedDataDictionary =
      std::pair<size_t, std::unique_ptr<BaseTrackEventInternedData>>;
  std::array<InternedDataDictionary, kMaxInternedDataFields> interned_data_ =
      {};
};

// The backend portion of the track event trace point implemention. Outlined to
// a separate .cc file so it can be shared by different track event category
// namespaces.
class TrackEventInternal {
 public:
  static bool Initialize(
      bool (*register_data_source)(const DataSourceDescriptor&));

  static void EnableTracing(const TrackEventCategoryRegistry& registry,
                            const DataSourceConfig& config,
                            uint32_t instance_index);
  static void DisableTracing(const TrackEventCategoryRegistry& registry,
                             uint32_t instance_index);

  static perfetto::TrackEventContext WriteEvent(
      TraceWriterBase*,
      TrackEventIncrementalState*,
      const char* category,
      const char* name,
      perfetto::protos::pbzero::TrackEvent::Type);
};

}  // namespace internal
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_INTERNAL_TRACK_EVENT_INTERNAL_H_
