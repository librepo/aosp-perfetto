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

#ifndef INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_READ_H_
#define INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_READ_H_

#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/threading/channel.h"

namespace perfetto {
namespace base {

template <typename T>
base::Stream<T> ReadChannelStream(Channel<T>* channel) {
  class ReadImpl : public base::StreamPollable<T> {
   public:
    explicit ReadImpl(Channel<T>* reader) : reader_(reader) {}

    base::StreamPollResult<T> PollNext(base::PollContext& ctx) override {
      auto result = reader_->Read();
      if (!result.item.has_value()) {
        if (result.is_closed) {
          return base::DonePollResult();
        }
        ctx.RegisterInterested(reader_->read_fd());
        return base::PendingPollResult();
      }
      return std::move(*result.item);
    }

   private:
    Channel<T>* reader_ = nullptr;
  };
  return base::MakeStream<ReadImpl>(channel);
}

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_READ_H_
