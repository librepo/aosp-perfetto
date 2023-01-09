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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_H_

#include <memory>

#include "perfetto/ext/base/futures/future_internal.h"
#include "perfetto/ext/base/futures/poll_internal.h"

namespace perfetto {
namespace base {

template <typename T>
class Future {
 public:
  using PollableItem = T;

  // Public API.
  template <typename Function /* = Future<U>(T) */>
  Future<FutureReturn<Function, T>> ContinueWith(Function fn) && {
    return MakeFuture<ContinueWithImpl<Function, T>>(std::move(*this),
                                                     std::move(fn));
  }

  template <typename Function /* = Stream<U>(T) */>
  Stream<StreamReturn<Function, T>> ContinueWithStream(Function fn) && {
    return MakeStream<ContinueWithStreamImpl<Function, T>>(std::move(*this),
                                                           std::move(fn));
  }

  // Internal implementation.
  Future(T item) : pollable_(new ImmediateImpl<T>(std::move(item))) {}
  explicit Future(std::unique_ptr<Pollable<T>> pollable)
      : pollable_(std::move(pollable)) {}

  PollResult<T> Poll(PollContext& ctx) { return pollable_->Poll(ctx); }

 private:
  ErasedPollableStorage<Pollable<T>> pollable_;
};

template <typename T>
class Stream {
 public:
  using PollableItem = T;

  // Public API.
  template <typename Function /* = Future<U>(T) */>
  Stream<FutureReturn<Function, T>> Map(Function map_fn) && {
    return MakeStream<MapStreamImpl<Function, T>>(std::move(*this),
                                                  std::move(map_fn));
  }

  template <typename Collector /* = Optional<U>(Optional<T>) */>
  Future<CollectorReturn<Collector, T>> Collect(Collector collector) && {
    return MakeFuture<CollectImpl<Collector, T>>(std::move(*this),
                                                 std::move(collector));
  }

  // Internal implementation.
  explicit Stream(std::unique_ptr<StreamPollable<T>> pollable)
      : pollable_(std::move(pollable)) {}

  PollResult<StreamResult<T>> Poll(PollContext& ctx) {
    return pollable_->Poll(ctx);
  }

 private:
  ErasedPollableStorage<StreamPollable<T>> pollable_;
};

template <typename T>
Stream<T> StreamFrom(std::vector<T> vector) {
  return MakeStream<ImmediateStreamImpl<T>>(std::move(vector));
}

template <typename T>
Stream<T> EmptyStream() {
  return StreamFrom(std::vector<T>());
}

template <typename T, typename... Elements>
Stream<T> StreamOf(T first, Elements... rest) {
  std::vector<T> values;
  AddAllToVector(values, std::forward<T>(first),
                 std::forward<Elements>(rest)...);
  return StreamFrom(std::move(values));
}

template <typename T>
Stream<T> FlattenStreams(std::vector<Stream<T>> streams) {
  return MakeStream<FlattenImpl<T>>(std::move(streams));
}

inline AllOkCollectorImpl AllOkCollector() {
  return AllOkCollectorImpl();
}

template <typename T>
VectorCollectorImpl<T> VectorCollector() {
  return VectorCollectorImpl<T>();
}

template <typename T>
inline FutureCheckedCollectorImpl<T> ToFutureCheckedCollector() {
  return FutureCheckedCollectorImpl<T>();
}

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_H_
