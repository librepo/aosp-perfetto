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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_FTRACE_CLOCK_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_FTRACE_CLOCK_TRACKER_H_

#include <stdint.h>
#include <unordered_map>
#include <unordered_set>

#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class FtraceClockTracker : public Destructible {
 public:
  // Declared public for testing only.
  explicit FtraceClockTracker(TraceProcessorContext*);
  FtraceClockTracker(const FtraceClockTracker&) = delete;
  FtraceClockTracker& operator=(const FtraceClockTracker&) = delete;
  ~FtraceClockTracker() override;
  static FtraceClockTracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->ftrace_clock_tracker) {
      context->ftrace_clock_tracker.reset(new FtraceClockTracker(context));
    }
    return static_cast<FtraceClockTracker*>(
        context->ftrace_clock_tracker.get());
  }

  void ClockSetRate(int64_t timestamp, StringId name, uint32_t rate);

 private:
  TraceProcessorContext* const context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FTRACE_FTRACE_CLOCK_TRACKER_H_
