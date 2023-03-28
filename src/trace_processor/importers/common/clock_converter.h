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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CLOCK_CONVERTER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CLOCK_CONVERTER_H_

#include <stdint.h>

#include <array>
#include <cinttypes>
#include <map>
#include <random>
#include <set>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/common/metadata_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"

namespace perfetto {
namespace trace_processor {

class ClockConverter {
 public:
  using ClockId = int64_t;
  using Timestamp = int64_t;
  explicit ClockConverter(TraceProcessorContext*);
  virtual ~ClockConverter();

  base::StatusOr<std::string> ToAbsTimeStr(Timestamp ts) {
    printf("Is initialized: %d\n", is_initialized);
    base::StatusOr<Timestamp> real_time_ts = FromTraceTime(ts, kRealClock);
    if (!real_time_ts.ok())
      return real_time_ts.status();

    constexpr int64_t one_second_in_ns = 1LL * 1000LL * 1000LL * 1000LL;
    int64_t s = *real_time_ts / one_second_in_ns;
    int64_t ns = *real_time_ts % one_second_in_ns;

    time_t time_s = static_cast<time_t>(s);
    struct tm* time_tm = gmtime(&time_s);

    int seconds = time_tm->tm_sec;
    int minutes = time_tm->tm_min;
    int hours = time_tm->tm_hour;
    int day = time_tm->tm_mday;
    int month = time_tm->tm_mon + 1;
    int year = time_tm->tm_year + 1900;

    base::StackString<64> buf("%04d-%02d-%02dT%02d:%02d:%02d.%09" PRId64, year,
                              month, day, hours, minutes, seconds, ns);
    return buf.ToStdString();
  }
  base::StatusOr<Timestamp> ToMonotonic(Timestamp ts) {
    return FromTraceTime(ts, kMonoClock);
  }

 private:
  using Timeline = std::map<Timestamp, Timestamp>;
  void Initialize() {
    PERFETTO_CHECK(!is_initialized);
    is_initialized = true;
    printf("Real clock id - %lu", kRealClock);
    for (auto it = context_->storage->clock_snapshot_table().IterateRows(); it;
         ++it) {
      printf("Snapshot: clockid - %lu", it.clock_id());
      if (it.clock_id() == kRealClock)
        real_clock_timeline_[it.ts()] = it.clock_value();
      else if (it.clock_id() == kMonoClock)
        mono_clock_timeline_[it.ts()] = it.clock_value();
    }
  }
  base::StatusOr<Timestamp> FromTraceTime(Timestamp ts, ClockId target_clock) {
    printf("Is initialized: %s\n", is_initialized ? "true" : "false");
    if (PERFETTO_UNLIKELY(!is_initialized)) {
      printf("Initialize\n");
      Initialize();
    }

    PERFETTO_DCHECK(target_clock == kRealClock || target_clock == kMonoClock);
    Timeline* timeline;
    if (target_clock == kRealClock)
      timeline = &real_clock_timeline_;
    else
      timeline = &mono_clock_timeline_;

    if (timeline->empty()) {
      printf("Target clock not in the trace\n");
      return base::ErrStatus("Target clock is not in the trace.");
    }

    auto next_snapshot = timeline->lower_bound(ts);
    if (next_snapshot->first == ts || next_snapshot == timeline->begin())
      return next_snapshot->second;

    if (next_snapshot == timeline->end()) {
      next_snapshot--;
      return next_snapshot->second;
    }

    auto prev_snapshot = next_snapshot;
    prev_snapshot--;

    return std::min(prev_snapshot->second + ts - prev_snapshot->first,
                    next_snapshot->second);
  }

  TraceProcessorContext* context_;
  bool is_initialized = false;

  static constexpr int64_t kRealClock =
      protos::pbzero::ClockSnapshot::Clock::REALTIME;
  static constexpr int64_t kMonoClock = protos::pbzero::BUILTIN_CLOCK_MONOTONIC;

  Timeline real_clock_timeline_ = {};
  Timeline mono_clock_timeline_ = {};
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_CLOCK_CONVERTER_H_
