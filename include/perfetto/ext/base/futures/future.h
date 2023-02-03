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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_H_

#include <memory>

#include "perfetto/ext/base/futures/combinators.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/status_or.h"

namespace perfetto {
namespace base {

// Creates a Future<T> from P, a subclass of FuturePollable<T>.
// This follows the same pattern of std::make_unique, std::make_shared etc.
template <typename P, typename... Args>
Future<typename P::PollT> MakeFuture(Args... args) {
  using T = typename P::PollT;
  return Future<T>(
      std::unique_ptr<FuturePollable<T>>(new P(std::forward<Args>(args)...)));
}

// A value of type T which is computed asynchronously.
//
// The result of long running compute/IO operations may not be available
// immediately. This class acts as a representation of the value which will be
// produced at some point in the future. Callers can then be notified of the
// result once it's available to be processed.
//
// This class takes heavy inspiration from the implementation of Futures in
// Rust. Specifically, this implementation is:
//  - pull-based/lazy: they do nothing until "polled" i.e. driven to completion
//    by a base::TaskRunner. The implementation of this is provided by
//    base::TaskRunnerPoller.
//  - backpressured: because futures are "polled", the result is only
//    requested when it can be processed on the base::TaskRunner thread.
//  - cancellable: by just destroying the future (or rather the TaskRunnerPoller
//    wrapping the future), the computation can be cancelled. Note, however,
//    this only cancels the computation being done by the TaskRunnerThread.
//    It is up to the implementation of the source future to propogate
//    cancellation across thread/socket/pipe boundary.
//
// TODO: discuss Future<T> vs FuturePollable<T>.
//
// Design doc: TODO
template <typename T>
class Future final {
 public:
  using PollT = T;

  explicit Future(std::unique_ptr<FuturePollable<T>> pollable)
      : pollable_(std::move(pollable)) {}
  Future(T item) : pollable_(new ImmediateImpl<T>(std::move(item))) {}

  // TODO
  template <typename Function /* U(T) or Future<U>(T) */,
            typename U = FutureReturn<Function, T>>
  Future<U> ContinueWith(Function fn) && {
    return MakeFuture<ContinueWithImpl<Function, T>>(std::move(*this),
                                                     std::move(fn));
  }

  // TODO
  FuturePollResult<T> Poll(PollContext& ctx) { return pollable_->Poll(ctx); }

 private:
  // TOOD(lalitm): if performance becomes a problem, this can be changed to
  // something more efficient e.g. either storage in a stack allocated buffer
  // or with bump-pointer allocation. The current usage is all in
  // non-performance critical code and so this just doesn't seem important
  // enough to invest time into.
  std::unique_ptr<FuturePollable<T>> pollable_;
};

using StatusFuture = base::Future<base::Status>;

template <typename T>
using StatusOrFuture = base::Future<base::StatusOr<T>>;

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_FUTURE_H_
