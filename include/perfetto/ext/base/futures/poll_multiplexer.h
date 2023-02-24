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
  explicit PollMultiplexer(uint32_t multiplex_count);

  void UpdateReady(PollContext& ctx) { ready_handles_ = ctx.ready_handles(); }

  base::Optional<PollContext> ShouldPoll(uint32_t idx);

  bool IsInterestedSetEmpty(uint32_t idx) {
    return multiplex_state_[idx].interested_handles.empty();
  }

  void ClearInterested(uint32_t idx) {
    multiplex_state_[idx].interested_handles.clear();
  }

  PendingPollResult RegisterAllInterestedUpstream(PollContext& upstream_ctx);

 private:
  struct MultiplexState {
    FlatSet<PlatformHandle> interested_handles;
  };
  std::vector<MultiplexState> multiplex_state_;
  FlatSet<PlatformHandle> ready_handles_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_MULTIPLEXER_H_
