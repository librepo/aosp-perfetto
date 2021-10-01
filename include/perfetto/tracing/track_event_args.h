/*
 * Copyright (C) 2021 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_TRACING_TRACK_EVENT_ARGS_H_
#define INCLUDE_PERFETTO_TRACING_TRACK_EVENT_ARGS_H_

#include "perfetto/tracing/event_context.h"

namespace perfetto {

namespace internal {

// As in C++11 automatic type deduction isn't available for functions, but is
// available for lambdas, we need these helpers to be able to return lambdas
// from functions.
auto FlowHelper = [](uint64_t flow_id) {
  return [flow_id](perfetto::EventContext& ctx) {
    ctx.event()->add_flow_ids(flow_id);
  };
};
auto TerminatingFlowHelper = [](uint64_t flow_id) {
  return [flow_id](perfetto::EventContext& ctx) {
    ctx.event()->add_terminating_flow_ids(flow_id);
  };
};

}  // namespace internal

// An helper to add |flow_id| as a non-terminating flow id to TRACE_EVENT
// inline: TRACE_EVENT(..., perfetto::Flow(42));
PERFETTO_EXPORT PERFETTO_ALWAYS_INLINE inline auto Flow(uint64_t flow_id)
    -> decltype(internal::FlowHelper(flow_id)) {
  return internal::FlowHelper(flow_id);
}

// An helper to add |flow_id| as a terminating flow id to TRACE_EVENT inline:
// TRACE_EVENT(..., perfetto::TerminatingFlow(42));
PERFETTO_EXPORT PERFETTO_ALWAYS_INLINE inline auto TerminatingFlow(
    uint64_t flow_id) -> decltype(internal::TerminatingFlowHelper(flow_id)) {
  return internal::TerminatingFlowHelper(flow_id);
}

}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_TRACING_TRACK_EVENT_ARGS_H_
