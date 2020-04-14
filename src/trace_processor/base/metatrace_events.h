/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_BASE_METATRACE_EVENTS_H_
#define SRC_TRACE_PROCESSOR_BASE_METATRACE_EVENTS_H_

#include <array>

#include "src/trace_processor/types/query.h"

namespace perfetto {
namespace trace_processor {
namespace metatrace {

// clang-format off

// DO NOT remove or reshuffle items in this list, only append. The ID of these
// events are an ABI, the trace processor relies on these to open old traces.
#define PERFETTO_TP_METATRACE_EVENTS(F) \
  F(TP_QUERY_PREPARE),                  \
  F(DB_TABLE_XFILTER),                  \
  F(SPAN_JOIN_XFILTER),                 \
  F(DB_TABLE_FILTER_AND_SORT),          \
  F(DYNAMIC_TABLE_GENERATE),            \
  F(RPC_RAW_QUERY),                     \
  F(RPC_COMPUTE_METRIC)

// clang-format on

#define PERFETTO_TP_METATRACE_IDENTITY(name) name
#define PERFETTO_TP_METATRACE_TOSTRING(name) #name

enum EventId : uint16_t {
  PERFETTO_TP_METATRACE_EVENTS(PERFETTO_TP_METATRACE_IDENTITY),
  EVENTS_MAX
};
constexpr char const* kEventNames[] = {
    PERFETTO_TP_METATRACE_EVENTS(PERFETTO_TP_METATRACE_TOSTRING)};

}  // namespace metatrace
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_BASE_METATRACE_EVENTS_H_
