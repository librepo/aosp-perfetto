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

#ifndef SRC_TRACE_REDACTION_SCRUB_FTRACE_EVENTS_H_
#define SRC_TRACE_REDACTION_SCRUB_FTRACE_EVENTS_H_

#include <array>

#include "protos/perfetto/trace/ftrace/ftrace_event.pbzero.h"
#include "trace_redaction_framework.h"

namespace perfetto::trace_redaction {

class ScrubFtraceEvents final : public TransformPrimitive {
 public:
  base::Status Transform(const Context& context,
                         std::string* packet) const override;

 private:
  constexpr static std::array kAllowList = {
      protos::pbzero::FtraceEvent::kSchedSwitchFieldNumber,
      protos::pbzero::FtraceEvent::kCpuFrequencyFieldNumber,
      protos::pbzero::FtraceEvent::kCpuIdleFieldNumber,
      protos::pbzero::FtraceEvent::kSchedBlockedReasonFieldNumber,
      protos::pbzero::FtraceEvent::kSchedWakingFieldNumber,
      protos::pbzero::FtraceEvent::kSuspendResumeFieldNumber,
      protos::pbzero::FtraceEvent::kTaskNewtaskFieldNumber,
      protos::pbzero::FtraceEvent::kTaskRenameFieldNumber,
      protos::pbzero::FtraceEvent::kSchedProcessFreeFieldNumber,
      protos::pbzero::FtraceEvent::kRssStatFieldNumber,
      protos::pbzero::FtraceEvent::kIonHeapShrinkFieldNumber,
      protos::pbzero::FtraceEvent::kIonHeapGrowFieldNumber,
      protos::pbzero::FtraceEvent::kIonStatFieldNumber,
      protos::pbzero::FtraceEvent::kIonBufferCreateFieldNumber,
      protos::pbzero::FtraceEvent::kIonBufferDestroyFieldNumber,
      protos::pbzero::FtraceEvent::kDmaHeapStatFieldNumber,
      protos::pbzero::FtraceEvent::kRssStatThrottledFieldNumber,

      // TODO: Some fields should be retained, but they carry too much risk
      // without additional redaction. This list should be configured in a build
      // primitive so that they can be optionally included.
      //
      // TODO: Some fields will create new packets (e.g. binder calls may create
      // new spans. This is currently not supported (generated packets still
      // need to be redacted).
      //
      // protos::pbzero::FtraceEvent::kPrintFieldNumber,
      // protos::pbzero::FtraceEvent::kBinderTransactionFieldNumber,
      // protos::pbzero::FtraceEvent::kBinderTransactionReceivedFieldNumber,
      // protos::pbzero::FtraceEvent::kBinderSetPriorityFieldNumber,
      // protos::pbzero::FtraceEvent::kBinderLockedFieldNumber,
      // protos::pbzero::FtraceEvent::kBinderUnlockFieldNumber,
  };

  // Tests if a ftrace event should be retained (not removed).
  static bool ShouldKeepEvent(protos::pbzero::FtraceEvent::Decoder event);
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_SCRUB_FTRACE_EVENTS_H_
