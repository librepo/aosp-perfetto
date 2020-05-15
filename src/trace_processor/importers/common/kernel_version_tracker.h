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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_KERNEL_VERSION_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_KERNEL_VERSION_TRACKER_H_

#include <utility>

#include "perfetto/ext/base/optional.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/gfp_flags.h"
#include "src/trace_processor/types/task_state.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

class KernelVersionTracker : public Destructible {
 public:
  KernelVersionTracker(const KernelVersionTracker&) = delete;
  KernelVersionTracker& operator=(const KernelVersionTracker&) = delete;
  virtual ~KernelVersionTracker();
  static KernelVersionTracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->kernel_version_tracker) {
      context->kernel_version_tracker.reset(new KernelVersionTracker(context));
    }
    return static_cast<KernelVersionTracker*>(
        context->kernel_version_tracker.get());
  }

  void SetKernelVersion(base::StringView name, base::StringView release);

  ftrace_utils::TaskState ParseTaskState(uint16_t state);

  void WriteGfpFlag(uint64_t value, base::StringWriter* writer) {
    WriteGfpFlag(value, version_, writer);
  }

 private:
  explicit KernelVersionTracker(TraceProcessorContext*);

  TraceProcessorContext* const context_;
  base::Optional<std::pair<uint32_t, uint32_t>> version_;
};
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_KERNEL_VERSION_TRACKER_H_
