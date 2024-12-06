/*
 * Copyright (C) 2024 The Android Open Source Project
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
#include <cstdint>
#include <cstring>
#include <ctime>
#include <optional>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_view.h"
#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/importers/common/tracks.h"
#include "src/trace_processor/importers/common/tracks_common.h"
#include "src/trace_processor/importers/perf/perf_counter.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/perf_tables_py.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/track_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/types/variadic.h"

namespace perfetto::trace_processor::perf_importer {

namespace {

constexpr auto kBytesPerField = 8;

size_t CountSetFlags(uint64_t sample_type) {
  return static_cast<size_t>(__builtin_popcountll(sample_type));
}

std::optional<size_t> TimeOffsetFromEndOfNonSampleRecord(
    const perf_event_attr& attr) {
  constexpr uint64_t kFlagsFromTimeToEnd =
      PERF_SAMPLE_TIME | PERF_SAMPLE_ID | PERF_SAMPLE_STREAM_ID |
      PERF_SAMPLE_CPU | PERF_SAMPLE_IDENTIFIER;
  if (!attr.flags.sample_id_all || !(attr.sample_type & PERF_SAMPLE_TIME)) {
    return std::nullopt;
  }
  return CountSetFlags(attr.sample_type & kFlagsFromTimeToEnd) * kBytesPerField;
}

std::optional<size_t> TimeOffsetFromStartOfSampleRecord(
    const perf_event_attr& attr) {
  constexpr uint64_t kFlagsFromStartToTime =
      PERF_SAMPLE_IDENTIFIER | PERF_SAMPLE_IP | PERF_SAMPLE_TID;
  if (!(attr.sample_type & PERF_SAMPLE_TIME)) {
    return std::nullopt;
  }
  return CountSetFlags(attr.sample_type & kFlagsFromStartToTime) *
         kBytesPerField;
}

std::optional<size_t> IdOffsetFromStartOfSampleRecord(
    const perf_event_attr& attr) {
  constexpr uint64_t kFlagsFromStartToId = PERF_SAMPLE_IDENTIFIER |
                                           PERF_SAMPLE_IP | PERF_SAMPLE_TID |
                                           PERF_SAMPLE_TIME | PERF_SAMPLE_ADDR;

  if (attr.sample_type & PERF_SAMPLE_IDENTIFIER) {
    return 0;
  }

  if (attr.sample_type & PERF_SAMPLE_ID) {
    return CountSetFlags(attr.sample_type & kFlagsFromStartToId) *
           kBytesPerField;
  }
  return std::nullopt;
}

std::optional<size_t> IdOffsetFromEndOfNonSampleRecord(
    const perf_event_attr& attr) {
  constexpr uint64_t kFlagsFromIdToEnd =
      PERF_SAMPLE_ID | PERF_SAMPLE_STREAM_ID | PERF_SAMPLE_CPU |
      PERF_SAMPLE_IDENTIFIER;

  if (attr.sample_type & PERF_SAMPLE_IDENTIFIER) {
    return kBytesPerField;
  }

  if (attr.sample_type & PERF_SAMPLE_ID) {
    return CountSetFlags(attr.sample_type & kFlagsFromIdToEnd) * kBytesPerField;
  }

  return std::nullopt;
}

size_t GetSampleIdSize(const perf_event_attr& attr) {
  constexpr uint64_t kSampleIdFlags = PERF_SAMPLE_TID | PERF_SAMPLE_TIME |
                                      PERF_SAMPLE_ID | PERF_SAMPLE_STREAM_ID |
                                      PERF_SAMPLE_CPU | PERF_SAMPLE_IDENTIFIER;
  return CountSetFlags(attr.sample_type & kSampleIdFlags) * kBytesPerField;
}

ClockTracker::ClockId ExtractClockId(const perf_event_attr& attr) {
  if (!attr.flags.use_clockid) {
    return protos::pbzero::BUILTIN_CLOCK_PERF;
  }
  switch (attr.clockid) {
    // Linux perf uses the values in <time.h> not sure if these are portable
    // across platforms, so using the actual values here just in case.
    case 0:  // CLOCK_REALTIME
      return protos::pbzero::BUILTIN_CLOCK_REALTIME;
    case 1:  // CLOCK_MONOTONIC
      return protos::pbzero::BUILTIN_CLOCK_MONOTONIC;
    case 4:  // CLOCK_MONOTONIC_RAW
      return protos::pbzero::BUILTIN_CLOCK_MONOTONIC_RAW;
    case 5:  // CLOCK_REALTIME_COARSE
      return protos::pbzero::BUILTIN_CLOCK_REALTIME_COARSE;
    case 6:  // CLOCK_MONOTONIC_COARSE
      return protos::pbzero::BUILTIN_CLOCK_MONOTONIC_COARSE;
    case 7:  // CLOCK_BOOTTIME
      return protos::pbzero::BUILTIN_CLOCK_BOOTTIME;
    default:
      return protos::pbzero::BUILTIN_CLOCK_UNKNOWN;
  }
}

const char* ToClockIdString(ClockTracker::ClockId clock_id) {
  switch (clock_id) {
    case protos::pbzero::BUILTIN_CLOCK_REALTIME:
      return "REALTIME";
    case protos::pbzero::BUILTIN_CLOCK_MONOTONIC:
      return "MONOTONIC";
    case protos::pbzero::BUILTIN_CLOCK_MONOTONIC_RAW:
      return "MONOTONIC_RAW";
    case protos::pbzero::BUILTIN_CLOCK_REALTIME_COARSE:
      return "REALTIME_COARSE";
    case protos::pbzero::BUILTIN_CLOCK_MONOTONIC_COARSE:
      return "MONOTONIC_COARSE";
    case protos::pbzero::BUILTIN_CLOCK_BOOTTIME:
      return "BOOTTIME";
    case protos::pbzero::BUILTIN_CLOCK_UNKNOWN:
      return "UNKNOWN";
    case protos::pbzero::BUILTIN_CLOCK_PERF:
      return "PERF";
    default:
      // ExtractClockId can only return one of these.
      PERFETTO_FATAL("Unreachable");
  }
}

tables::LinuxPerfEventAttrTable::Id InternAttr(
    TraceProcessorContext* context,
    tables::LinuxPerfSessionTable::Id perf_session_id,
    const perf_event_attr& attr) {
  tables::LinuxPerfEventAttrTable::Row row;
  row.perf_session_id = perf_session_id;
  row.event_type = attr.type;
  row.config = static_cast<int64_t>(attr.config);
  if (attr.flags.freq) {
    row.sample_period = std::nullopt;
    row.sample_freq = attr.sample_freq;
  } else {
    row.sample_period = attr.sample_period;
    row.sample_freq = std::nullopt;
  }
  row.sample_type = static_cast<int64_t>(attr.sample_type);
  row.read_format = static_cast<int64_t>(attr.read_format);
  row.flags_bitmask = static_cast<int64_t>(attr.bitset);
  row.wakeup_events = attr.wakeup_events;
  row.wakeup_watermark = attr.wakeup_watermark;
  row.config1 = static_cast<int64_t>(attr.config1);
  row.config2 = static_cast<int64_t>(attr.config2);
  row.clockid =
      context->storage->InternString(ToClockIdString(ExtractClockId(attr)));
  row.aux_watermark = attr.aux_watermark;
  row.sample_max_stack = attr.sample_max_stack;
  row.aux_sample_size = attr.aux_sample_size;
  return context->storage->mutable_linux_perf_event_attr_table()
      ->Insert(row)
      .id;
}

}  // namespace

PerfEventAttr::PerfEventAttr(TraceProcessorContext* context,
                             tables::LinuxPerfSessionTable::Id perf_session_id,
                             perf_event_attr attr)
    : context_(context),
      clock_id_(ExtractClockId(attr)),
      attr_(attr),
      attr_id_(InternAttr(context, perf_session_id, attr)),
      time_offset_from_start_(TimeOffsetFromStartOfSampleRecord(attr_)),
      time_offset_from_end_(TimeOffsetFromEndOfNonSampleRecord(attr_)),
      id_offset_from_start_(IdOffsetFromStartOfSampleRecord(attr_)),
      id_offset_from_end_(IdOffsetFromEndOfNonSampleRecord(attr_)),
      sample_id_size_(GetSampleIdSize(attr_)) {}

PerfEventAttr::~PerfEventAttr() = default;

void PerfEventAttr::SetEventName(std::string event_name) {
  context_->storage->mutable_linux_perf_event_attr_table()
      ->FindById(attr_id_)
      ->set_event_name(context_->storage->InternString(event_name));
}

}  // namespace perfetto::trace_processor::perf_importer
