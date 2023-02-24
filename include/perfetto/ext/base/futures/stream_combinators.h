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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_STREAM_COMBINATORS_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_STREAM_COMBINATORS_H_

#include <utility>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/futures/combinators.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/poll_multiplexer.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/status_or.h"

namespace perfetto {
namespace base {

template <typename T>
class Stream;

template <typename T, typename... Elements>
void AddAllToVector(std::vector<T>&) {}

template <typename T, typename... Elements>
void AddAllToVector(std::vector<T>& vec, T first, Elements... rest) {
  vec.emplace_back(std::forward<T>(first));
  AddAllToVector(vec, std::forward<Elements>(rest)...);
}

// For a Function which returns Stream<U>, returns the U.
template <typename Function, typename T>
using StreamReturn =
    typename std::invoke_result<Function, T>::type::PollableItem;

template <typename T>
class ImmediateStreamImpl : public StreamPollable<T> {
 public:
  explicit ImmediateStreamImpl(std::vector<T> values)
      : values_(std::move(values)) {}

  StreamPollResult<T> PollNext(PollContext&) override {
    if (index_ >= values_.size()) {
      return DonePollResult();
    }
    return StreamPollResult<T>(std::move(values_[index_++]));
  }

 private:
  std::vector<T> values_;
  uint32_t index_ = 0;
};

template <typename Function, typename A>
class MapStreamImpl : public StreamPollable<FutureReturn<Function, A>> {
 public:
  using B = FutureReturn<Function, A>;

  MapStreamImpl(Stream<A> stream, Function map_fn)
      : stream_(std::move(stream)), map_fn_(std::move(map_fn)) {}

  StreamPollResult<B> PollNext(PollContext& context) override {
    if (future_) {
      return PollFuture(context);
    }
    ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, stream_.PollNext(context));
    if (res.IsDone()) {
      return DonePollResult();
    }
    future_ = map_fn_(std::move(res.item()));
    return PollFuture(context);
  }

 private:
  StreamPollResult<B> PollFuture(PollContext& context) {
    ASSIGN_OR_RETURN_IF_PENDING_FUTURE(res, future_->Poll(context));
    future_ = nullopt;
    return res;
  }

  Stream<A> stream_;
  Optional<Future<B>> future_;
  Function map_fn_;
};

template <typename T>
class ConcatStreamImpl : public StreamPollable<T> {
 public:
  explicit ConcatStreamImpl(Stream<T> first, Stream<T> second)
      : first_(std::move(first)), second_(std::move(second)) {}

  StreamPollResult<T> PollNext(PollContext& context) override {
    if (first_) {
      ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, first_->PollNext(context));
      if (!res.IsDone()) {
        return res.item();
      }
      first_ = base::nullopt;
    }
    return second_.PollNext(context);
  }

 private:
  base::Optional<Stream<T>> first_;
  Stream<T> second_;
};

template <typename T, typename Function>
class OnDestroyStreamImpl : public StreamPollable<T> {
 public:
  explicit OnDestroyStreamImpl(Function fn) : fn_(std::move(fn)) {}
  ~OnDestroyStreamImpl() override { fn_(); }

  StreamPollResult<T> PollNext(PollContext&) override {
    return DonePollResult();
  }

 private:
  Function fn_;
};

template <typename Collector, typename T>
class CollectImpl : public FuturePollable<typename Collector::CollectedT> {
 public:
  using C = typename Collector::CollectedT;

  explicit CollectImpl(Stream<T> stream, Collector collector)
      : stream_(std::move(stream)), collector_(std::move(collector)) {}

  FuturePollResult<C> Poll(PollContext& context) override {
    for (;;) {
      ASSIGN_OR_RETURN_IF_PENDING_STREAM(res, stream_.PollNext(context));
      if (res.IsDone()) {
        return collector_.OnDone();
      }
      Optional<C> collected = collector_.OnNext(std::move(res.item()));
      if (collected.has_value()) {
        return std::move(collected.value());
      }
    }
  }

 private:
  Stream<T> stream_;
  Collector collector_;
};

template <typename T, typename C>
struct Collector {
  using CollectedT = C;
  Optional<C> OnNext(T value);
  C OnDone();
};

template <typename T>
struct VectorCollectorImpl : Collector<T, std::vector<T>> {
  Optional<std::vector<T>> OnNext(T value) {
    values.emplace_back(std::move(value));
    return nullopt;
  }
  std::vector<T> OnDone() { return values; }
  std::vector<T> values;
};

template <typename T>
struct FutureCheckedCollectorImpl : public Collector<T, T> {
  Optional<T> OnNext(T value) {
    PERFETTO_CHECK(!prev_value);
    prev_value = value;
    return nullopt;
  }
  T OnDone() { return *prev_value; }
  Optional<T> prev_value;
};

struct AllOkCollectorImpl : public Collector<Status, Status> {
  Optional<Status> OnNext(Status status) {
    return status.ok() ? base::nullopt : base::make_optional(std::move(status));
  }
  base::Status OnDone() { return base::OkStatus(); }
};

struct VoidCollectorImpl : public Collector<FVoid, FVoid> {
  Optional<FVoid> OnNext(FVoid) { return base::nullopt; }
  FVoid OnDone() { return FVoid(); }
};

template <typename T>
struct StatusOrVectorCollectorImpl
    : public Collector<base::StatusOr<T>, base::StatusOr<std::vector<T>>> {
  Optional<base::StatusOr<std::vector<T>>> OnNext(base::StatusOr<T> val_or) {
    if (!val_or.ok()) {
      return make_optional(val_or.status());
    }
    values.emplace_back(std::move(val_or.value()));
    return nullopt;
  }
  base::StatusOr<std::vector<T>> OnDone() { return std::move(values); }
  std::vector<T> values;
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

  StreamPollResult<T> PollNext(PollContext& upstream) override {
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
      StreamPollResult<T> res = stream->PollNext(*ctx);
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

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_STREAM_COMBINATORS_H_
