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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_INTERNAL_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_INTERNAL_H_

#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/poll_internal.h"
#include "perfetto/ext/base/futures/poll_multiplexer_internal.h"

namespace perfetto {
namespace base {

template <typename T>
class Future;

template <typename T>
class Stream;

template <typename T>
struct FutureReturnHelper {
  using Type = T;
};

template <typename T>
struct FutureReturnHelper<Future<T>> {
  using Type = T;
};

template <typename Function, typename T>
using FutureReturn = typename FutureReturnHelper<
    typename std::invoke_result<Function, T>::type>::Type;

template <typename Function, typename T>
using StreamReturn =
    typename std::invoke_result<Function, T>::type::PollableItem;

template <typename Collector, typename T>
using CollectorReturn =
    typename std::invoke_result<Collector, base::Optional<T>>::type::Item;

// Evaluates |expr|, which should return a PollResult. If the status is an
// error status, returns the status from the current function.
#define ASSIGN_OR_RETURN_IF_PENDING(var, expr)       \
  auto assign_and_return_if_poll_##var = (expr);     \
  do {                                               \
    if (assign_and_return_if_poll_##var.IsPending()) \
      return base::PendingPollResult();              \
  } while (0);                                       \
  auto var = std::move(assign_and_return_if_poll_##var.item())

template <typename T>
class ImmediateImpl : public Pollable<T> {
 public:
  explicit ImmediateImpl(T value) : value_(std::move(value)) {}

  PollResult<T> Poll(PollContext&) override {
    return PollResult<T>(std::move(value_));
  }

 private:
  T value_;
};

template <typename T>
class ImmediateStreamImpl : public StreamPollable<T> {
 public:
  explicit ImmediateStreamImpl(std::vector<T> values)
      : values_(std::move(values)) {}

  PollResult<StreamResult<T>> Poll(PollContext&) override {
    if (index_ >= values_.size()) {
      return DonePollResult();
    }
    return PollResult<StreamResult<T>>(std::move(values_[index_++]));
  }

 private:
  std::vector<T> values_;
  uint32_t index_ = 0;
};

template <typename Function, typename A>
class ContinueWithImpl : public Pollable<FutureReturn<Function, A>> {
 public:
  using B = FutureReturn<Function, A>;

  ContinueWithImpl(Future<A> first, Function second_fn)
      : first_(std::move(first)), second_fn_(std::move(second_fn)) {}

  PollResult<B> Poll(PollContext& context) override {
    PERFETTO_CHECK((first_ && second_fn_) || second_);
    if (first_) {
      ASSIGN_OR_RETURN_IF_PENDING(res, first_->Poll(context));
      first_ = nullopt;
      second_ = std::move(*second_fn_)(std::move(res));
    }
    return second_->Poll(context);
  }

 private:
  Optional<Future<A>> first_;
  Optional<Function> second_fn_;
  Optional<Future<B>> second_;
};

template <typename Function, typename A>
class ContinueWithStreamImpl
    : public StreamPollable<StreamReturn<Function, A>> {
 public:
  using B = StreamReturn<Function, A>;

  ContinueWithStreamImpl(Future<A> first, Function second_fn)
      : first_(std::move(first)), second_fn_(std::move(second_fn)) {}

  PollResult<StreamResult<B>> Poll(PollContext& context) override {
    PERFETTO_CHECK((first_ && second_fn_) || second_);
    if (first_) {
      ASSIGN_OR_RETURN_IF_PENDING(res, first_->Poll(context));
      first_ = nullopt;
      second_ = std::move(*second_fn_)(std::move(res));
    }
    return second_->Poll(context);
  }

 private:
  Optional<Future<A>> first_;
  Optional<Stream<B>> second_;
  Optional<Function> second_fn_;
};

template <typename Function, typename A>
class MapStreamImpl : public StreamPollable<FutureReturn<Function, A>> {
 public:
  using B = FutureReturn<Function, A>;

  MapStreamImpl(Stream<A> stream, Function map_fn)
      : stream_(std::move(stream)), map_fn_(std::move(map_fn)) {}

  PollResult<StreamResult<B>> Poll(PollContext& context) override {
    if (future_) {
      return PollFuture(context);
    }
    ASSIGN_OR_RETURN_IF_PENDING(res, stream_.Poll(context));
    if (res.IsDone()) {
      return DonePollResult();
    }
    future_ = map_fn_(std::move(res.item()));
    return PollFuture(context);
  }

 private:
  PollResult<StreamResult<B>> PollFuture(PollContext& context) {
    ASSIGN_OR_RETURN_IF_PENDING(res, future_->Poll(context));
    future_ = nullopt;
    return res;
  }

  Stream<A> stream_;
  Optional<Future<B>> future_;
  Function map_fn_;
};

// TODO(lalitm): consider replacing this with FlatMap instead at the cost of
// quite a bit more complexity of the outer stream as well.
template <typename T>
class FlattenImpl : public StreamPollable<T> {
 public:
  explicit FlattenImpl(std::vector<Stream<T>> streams)
      : multiplexer_(static_cast<uint32_t>(streams.size())) {
    for (auto& stream : streams) {
      streams_.emplace_back(std::move(stream));
    }
  }

  PollResult<StreamResult<T>> Poll(PollContext& upstream) override {
    multiplexer_.UpdateReady(upstream);
    for (uint32_t i = 0; i < streams_.size(); ++i) {
      auto& stream = streams_[i];
      if (!stream) {
        continue;
      }
      Optional<PollContext> ctx = multiplexer_.ShouldPoll(i);
      if (!ctx) {
        continue;
      }
      PollResult<StreamResult<T>> res = stream->Poll(*ctx);
      if (res.IsPending()) {
        PERFETTO_CHECK(!multiplexer_.IsInterestedSetEmpty(i));
        continue;
      }
      if (!res.IsDone()) {
        return res;
      }
      // StreamPollable has returned EOF. Clear it out and inform the
      // multiplexer.
      stream = nullopt;
      ++eof_streams_;
      multiplexer_.ClearInterested(i);
    }

    // Every child stream being EOF means we have reached EOF as well.
    if (eof_streams_ == streams_.size()) {
      return DonePollResult();
    }
    // Every remaining stream must be pending so we can make no further
    // progress.
    return multiplexer_.RegisterAllInterestedUpstream(upstream);
  }

 private:
  std::vector<Optional<Stream<T>>> streams_;
  PollMultiplexer multiplexer_;
  uint32_t eof_streams_ = 0;
};

template <typename Collector, typename T>
class CollectImpl : public Pollable<CollectorReturn<Collector, T>> {
 public:
  using C = CollectorReturn<Collector, T>;

  explicit CollectImpl(Stream<T> stream, Collector collector)
      : stream_(std::move(stream)), collector_(std::move(collector)) {}

  PollResult<C> Poll(PollContext& context) override {
    for (;;) {
      ASSIGN_OR_RETURN_IF_PENDING(res, stream_.Poll(context));
      if (res.IsDone()) {
        return std::move(collector_(nullopt).item());
      }
      StreamResult<C> collected = collector_(std::move(res.item()));
      if (!collected.IsDone()) {
        return std::move(collected.item());
      }
    }
  }

 private:
  Stream<T> stream_;
  Collector collector_;
};

template <typename T>
struct VectorCollectorImpl {
  StreamResult<std::vector<T>> operator()(Optional<T> value) {
    if (!value) {
      return StreamResult<std::vector<T>>(std::move(values));
    }
    values.emplace_back(std::move(*value));
    return StreamResult<std::vector<T>>(DonePollResult());
  }
  std::vector<T> values;
};

template <typename T>
struct FutureCheckedCollectorImpl {
  StreamResult<T> operator()(Optional<T> value) {
    if (prev_value) {
      PERFETTO_CHECK(!value);
      return StreamResult<T>(std::move(*prev_value));
    }
    PERFETTO_CHECK(value);
    prev_value = value;
    return StreamResult<T>(DonePollResult());
  }
  Optional<T> prev_value;
};

struct AllOkCollectorImpl {
  StreamResult<base::Status> operator()(Optional<Status> status) {
    if (!status) {
      return StreamResult<base::Status>(OkStatus());
    }
    return status->ok() ? StreamResult<base::Status>(DonePollResult())
                        : StreamResult<base::Status>(*status);
  }
};

template <typename T, typename... Elements>
void AddAllToVector(std::vector<T>&) {}

template <typename T, typename... Elements>
void AddAllToVector(std::vector<T>& vec, T first, Elements... rest) {
  vec.emplace_back(std::forward<T>(first));
  AddAllToVector(vec, std::forward<Elements>(rest)...);
}

template <typename P, typename... Args, typename T = typename P::PollableItem>
Future<T> MakeFuture(Args... args) {
  return Future<T>(
      std::unique_ptr<Pollable<T>>(new P(std::forward<Args>(args)...)));
}

template <typename P, typename... Args, typename T = typename P::PollableItem>
Stream<T> MakeStream(Args... args) {
  return Stream<T>(
      std::unique_ptr<StreamPollable<T>>(new P(std::forward<Args>(args)...)));
}

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_INTERNAL_H_
