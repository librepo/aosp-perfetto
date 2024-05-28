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

#ifndef SRC_TRACE_REDACTION_FILTER_SCHED_WAKING_EVENTS_H_
#define SRC_TRACE_REDACTION_FILTER_SCHED_WAKING_EVENTS_H_

#include "perfetto/ext/base/status_or.h"
#include "src/trace_redaction/trace_redaction_framework.h"

#include "protos/perfetto/trace/ftrace/ftrace_event_bundle.pbzero.h"

namespace perfetto::trace_redaction {

class FilterSchedWakingEvents : public TransformPrimitive {
 public:
  class Filter {
   public:
    virtual ~Filter();

    // The filter only exposes the wakee, and not the waker, because most
    // filtering logic only needs the wakee and while handling the waker logic
    // for ftrace events is trival, handling it for compact sched is non-trival
    // and easily implemented wrong.
    virtual bool Includes(const Context& context,
                          uint64_t ts,
                          int32_t wakee) const = 0;
  };

  base::Status Transform(const Context& context,
                         std::string* packet) const override;

  template <typename Filter>
  void emplace() {
    filter_ = std::make_unique<Filter>();
  }

 private:
  base::Status TransformFtraceEvents(
      const Context& context,
      protozero::ConstBytes events,
      protos::pbzero::FtraceEventBundle* events_message) const;

  base::StatusOr<bool> KeepFtraceEvent(const Context& context,
                                       protozero::ConstBytes event) const;

  base::Status TransformCompactSched(
      const Context& context,
      protozero::ConstBytes compact_sched,
      protos::pbzero::FtraceEventBundle::CompactSched* compact_sched_message)
      const;

  std::unique_ptr<Filter> filter_;
};

// Tests if the waking target (wakee) is part of the target package. If it is,
// the waking event should remain.
class KeepWakingTarget : public FilterSchedWakingEvents::Filter {
  bool Includes(const Context& context,
                uint64_t ts,
                int32_t wakee) const override;
};

}  // namespace perfetto::trace_redaction

#endif  // SRC_TRACE_REDACTION_FILTER_SCHED_WAKING_EVENTS_H_
