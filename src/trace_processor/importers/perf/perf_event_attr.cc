/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/trace_processor/importers/perf/perf_event_attr.h"

#include <cstddef>
#include <cstring>
#include <optional>

#include "src/trace_processor/importers/perf/perf_event.h"

namespace perfetto {
namespace trace_processor {
namespace perf_importer {

namespace {

std::optional<size_t> TimeOffsetFromEnd(const perf_event_attr& attr) {
  if (!attr.sample_id_all || !(attr.sample_type & PERF_SAMPLE_TIME)) {
    return std::nullopt;
  }
  return static_cast<size_t>(__builtin_popcountll(
             attr.sample_type &
             (PERF_SAMPLE_TIME | PERF_SAMPLE_ID | PERF_SAMPLE_STREAM_ID |
              PERF_SAMPLE_CPU | PERF_SAMPLE_IDENTIFIER))) *
         8;
}

std::optional<size_t> TimeOffsetFromStart(const perf_event_attr& attr) {
  if (!(attr.sample_type & PERF_SAMPLE_TIME)) {
    return std::nullopt;
  }
  return static_cast<size_t>(__builtin_popcountll(
             attr.sample_type &
             (PERF_SAMPLE_IDENTIFIER | PERF_SAMPLE_IP | PERF_SAMPLE_TID))) *
         8;
}

std::optional<size_t> IdOffsetFromPayloadStart(const perf_event_attr& attr) {
  constexpr uint64_t kFlagsBeforeId = PERF_SAMPLE_IDENTIFIER | PERF_SAMPLE_IP |
                                      PERF_SAMPLE_TID | PERF_SAMPLE_TIME |
                                      PERF_SAMPLE_ADDR;

  if (attr.sample_type & PERF_SAMPLE_IDENTIFIER) {
    return 0;
  }

  if (attr.sample_type & PERF_SAMPLE_ID) {
    return static_cast<uint64_t>(
               __builtin_popcountll(attr.sample_type & kFlagsBeforeId)) *
           8u;
  }
  return std::nullopt;
}

std::optional<size_t> IdOffsetFromPayloadEnd(const perf_event_attr& attr) {
  constexpr uint64_t kSampleIdFlags = PERF_SAMPLE_ID | PERF_SAMPLE_STREAM_ID |
                                      PERF_SAMPLE_CPU | PERF_SAMPLE_IDENTIFIER;

  if (attr.sample_type & PERF_SAMPLE_IDENTIFIER) {
    return 8;
  }

  if (attr.sample_type & PERF_SAMPLE_ID) {
    return static_cast<uint64_t>(
               __builtin_popcountll(attr.sample_type & kSampleIdFlags)) *
           8u;
  }

  return std::nullopt;
}
}  // namespace

PerfEventAttr::PerfEventAttr(perf_event_attr attr)
    : attr_(std::move(attr)),
      time_offset_from_start_(TimeOffsetFromStart(attr_)),
      time_offset_from_end_(TimeOffsetFromEnd(attr_)),
      id_offset_from_payload_start_(IdOffsetFromPayloadStart(attr_)),
      id_offset_from_payload_end_(IdOffsetFromPayloadEnd(attr_)) {}

}  // namespace perf_importer
}  // namespace trace_processor
}  // namespace perfetto
