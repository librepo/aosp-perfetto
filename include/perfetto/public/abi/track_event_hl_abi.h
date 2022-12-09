/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_PUBLIC_ABI_TRACK_EVENT_HL_ABI_H_
#define INCLUDE_PERFETTO_PUBLIC_ABI_TRACK_EVENT_HL_ABI_H_

#include <stdbool.h>
#include <stdint.h>

#include "perfetto/public/abi/track_event_abi.h"

// High level ABI to emit track events.
//
// For each tracepoint, the user must call PerfettoTeHlEmitImpl() once and pass
// it all the required data for the event. The function will iterate all enabled
// data source instances and serialize the tracing data as protobuf messages.

#ifdef __cplusplus
extern "C" {
#endif

enum PerfettoTeHlExtraType {
  PERFETTO_TE_HL_EXTRA_TYPE_REGISTERED_TRACK = 1,
  PERFETTO_TE_HL_EXTRA_TYPE_TIMESTAMP = 2,
  PERFETTO_TE_HL_EXTRA_TYPE_DYNAMIC_CATEGORY = 3,
  PERFETTO_TE_HL_EXTRA_TYPE_INT64_COUNTER = 4,
  PERFETTO_TE_HL_EXTRA_TYPE_DOUBLE_COUNTER = 5,
  PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_BOOL = 6,
  PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_UINT64 = 7,
  PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_INT64 = 8,
  PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_DOUBLE = 9,
  PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_STRING = 10,
  PERFETTO_TE_HL_EXTRA_TYPE_DEBUG_ARG_POINTER = 11,
  PERFETTO_TE_HL_EXTRA_TYPE_FLOW = 12,
  PERFETTO_TE_HL_EXTRA_TYPE_TERMINATING_FLOW = 13,
  PERFETTO_TE_HL_EXTRA_TYPE_FLUSH = 14,
};

// List of extra event parameters. Each type of parameter should embed this as
// its first member.
struct PerfettoTeHlExtra {
  // enum PerfettoTeHlExtraType. Identifies the exact type of this.
  uint32_t type;
  // Pointer to the next PerfettoTeHlExtra in the list or NULL.
  struct PerfettoTeHlExtra* next;
};

struct PerfettoTeHlExtraRegisteredTrack {
  struct PerfettoTeHlExtra header;
  struct PerfettoTeRegisteredTrackImpl* track;
};

struct PerfettoTeHlExtraTimestamp {
  struct PerfettoTeHlExtra header;
  struct PerfettoTeTimestamp timestamp;
};

struct PerfettoTeHlExtraDynamicCategory {
  struct PerfettoTeHlExtra header;
  struct PerfettoTeCategoryGroup* cat;
};

struct PerfettoTeHlExtraCounter {
  struct PerfettoTeHlExtra header;
  union {
    double double_value;
    int64_t int64_value;
  } value;
};

struct PerfettoTeHlExtraDebugArg {
  struct PerfettoTeHlExtra header;
  const char* name;
  union {
    bool bool_value;
    uint64_t uint64_value;
    int64_t int64_value;
    double double_value;
    const char* string_value;
    uintptr_t pointer_value;
  } value;
};

struct PerfettoTeHlExtraFlow {
  struct PerfettoTeHlExtra header;
  uint64_t id;
};

// Emits an event on all active track event data source instances.
// * `cat`: The registered category of the event, it knows on which data source
//          instancesthe event should be emitted. Use
//          `perfetto_te_all_categories` for dynamic categories.
// * `type`: enum PerfettoTeType
// * `name`: All events (except when PERFETTO_TE_TYPE_SLICE_END) can have an
//           associated name. It can be nullptr.
// * `extra_data`: Optional parameters associated with the events.
PERFETTO_SDK_EXPORT void PerfettoTeHlEmitImpl(
    struct PerfettoTeRegisteredCategoryImpl* cat,
    int32_t type,
    const char* name,
    struct PerfettoTeHlExtra* extra_data);

#ifdef __cplusplus
}
#endif

#endif  // INCLUDE_PERFETTO_PUBLIC_ABI_TRACK_EVENT_HL_ABI_H_
