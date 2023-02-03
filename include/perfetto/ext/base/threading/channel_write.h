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

#ifndef INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_WRITE_H_
#define INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_WRITE_H_

#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/poll.h"

namespace perfetto {
namespace base {

template <typename T>
base::Future<base::FVoid> WriteChannelFuture(Channel<T>* channel, T item) {
  class WriteImpl : public base::FuturePollable<base::FVoid> {
   public:
    WriteImpl(Channel<T>* writer, T to_write)
        : writer_(writer), to_write_(std::move(to_write)) {}

    base::FuturePollResult<base::FVoid> Poll(base::PollContext& ctx) override {
      if (!writer_->Write(std::move(to_write_))) {
        ctx.RegisterInterested(writer_->write_fd());
        return base::PendingPollResult();
      }
      return base::FVoid();
    }

   private:
    Channel<T>* writer_ = nullptr;
    T to_write_;
  };
  return base::MakeFuture<WriteImpl>(channel, std::move(item));
}


}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_WRITE_H_
