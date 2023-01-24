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

#ifndef INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_H_
#define INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_H_

#include <mutex>

#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/circular_queue.h"
#include "perfetto/ext/base/event_fd.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace base {

template <typename T>
class Channel {
 public:
  struct ReadResult {
    ReadResult(base::Optional<T> _item, bool _is_closed)
        : item(std::move(_item)), is_closed(_is_closed) {}

    bool operator==(const ReadResult& res) const {
      return item == res.item && is_closed == res.is_closed;
    }

    base::Optional<T> item;
    bool is_closed;
  };

  explicit Channel(uint32_t capacity_hint) : elements_(capacity_hint) {
    PERFETTO_CHECK(capacity_hint > 0);
    has_free_.Notify();
  }

  ReadResult Read() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (elements_.empty()) {
      return ReadResult(base::nullopt, is_closed_);
    }
    if (elements_.capacity() == elements_.size()) {
      has_free_.Notify();
    }
    T value = std::move(elements_.front());
    elements_.pop_front();
    if (elements_.empty()) {
      has_element_.Clear();
    }
    return ReadResult(value, is_closed_);
  }

  bool Write(T&& element) {
    std::lock_guard<std::mutex> lock(mutex_);
    PERFETTO_CHECK(!is_closed_);
    if (elements_.size() == elements_.capacity()) {
      return false;
    }
    if (elements_.empty()) {
      has_element_.Notify();
    }
    elements_.emplace_back(std::move(element));
    if (elements_.size() == elements_.capacity()) {
      has_free_.Clear();
    }
    return true;
  }

  void Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    is_closed_ = true;
    has_element_.Notify();
  }

  base::PlatformHandle read_fd() const { return has_element_.fd(); }
  base::PlatformHandle write_fd() const { return has_free_.fd(); }

 private:
  mutable std::mutex mutex_;
  base::CircularQueue<T> elements_;
  bool is_closed_ = false;

  base::EventFd has_element_;
  base::EventFd has_free_;
};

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

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREADING_CHANNEL_H_
