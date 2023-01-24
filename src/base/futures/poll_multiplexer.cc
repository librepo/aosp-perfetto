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

#include "perfetto/ext/base/futures/poll_multiplexer.h"

namespace perfetto {
namespace base {

PollMultiplexer::PollMultiplexer(uint32_t multiplex_count) {
  multiplex_state_.resize(multiplex_count);
}

base::Optional<PollContext> PollMultiplexer::ShouldPoll(uint32_t idx) {
  MultiplexState& state = multiplex_state_[idx];
  if (state.interested_handles.empty()) {
    return PollContext(&state.interested_handles, &ready_handles_);
  }
  for (PlatformHandle handle : ready_handles_) {
    if (state.interested_handles.count(handle)) {
      state.interested_handles.clear();
      return PollContext(&state.interested_handles, &ready_handles_);
    }
  }
  return base::nullopt;
}

PendingPollResult PollMultiplexer::RegisterAllInterestedUpstream(
    PollContext& upstream_ctx) {
  for (const MultiplexState& state : multiplex_state_) {
    upstream_ctx.RegisterAllInterested(state.interested_handles);
  }
  return PendingPollResult();
}

}  // namespace base
}  // namespace perfetto
