/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_MULTIPLEXER_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_MULTIPLEXER_H_

#include "perfetto/ext/base/futures/poll.h"

namespace perfetto {
namespace base {

class PollMultiplexer {
 public:
  explicit PollMultiplexer(uint32_t multiplex_count) {
    multiplex_state_.resize(multiplex_count);
  }

  void UpdateReady(PollContext& ctx) {
    if (ctx.ready_handles().size() == ready_fds_.size() &&
        std::equal(ctx.ready_handles().begin(), ctx.ready_handles().end(),
                   ready_fds_.begin())) {
      return;
    }
    ready_fds_ = ctx.ready_handles();
    for (MultiplexState& state : multiplex_state_) {
      state.seen_ready_fds = false;
    }
  }

  base::Optional<PollContext> ShouldPoll(uint32_t idx) {
    MultiplexState& state = multiplex_state_[idx];
    if (state.interested_fds.empty()) {
      return PollContext(&state.interested_fds, &ready_fds_);
    }
    if (state.seen_ready_fds) {
      return base::nullopt;
    }
    state.seen_ready_fds = true;
    for (PlatformHandle handle : ready_fds_) {
      if (state.interested_fds.count(handle)) {
        state.interested_fds.clear();
        break;
      }
    }
    if (state.interested_fds.empty()) {
      return PollContext(&state.interested_fds, &ready_fds_);
    }
    return base::nullopt;
  }

  bool IsInterestedSetEmpty(uint32_t idx) {
    return multiplex_state_[idx].interested_fds.empty();
  }

  void ClearInterested(uint32_t idx) {
    multiplex_state_[idx].interested_fds.clear();
  }

  PendingPollResult RegisterAllInterestedUpstream(PollContext& upstream_ctx) {
    for (const MultiplexState& state : multiplex_state_) {
      upstream_ctx.RegisterAllInterested(state.interested_fds);
    }
    return PendingPollResult();
  }

 private:
  struct MultiplexState {
    FlatSet<PlatformHandle> interested_fds;
    bool seen_ready_fds = false;
  };
  std::vector<MultiplexState> multiplex_state_;
  FlatSet<PlatformHandle> ready_fds_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_MULTIPLEXER_H_
