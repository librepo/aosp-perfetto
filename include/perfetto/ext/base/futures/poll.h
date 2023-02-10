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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_H_

#include "perfetto/base/flat_set.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace base {

// Forward declarations.
class PollContext;

// "Void" type for futures: this type can be used when a Future/Stream wants
// to return no value. We cannot use void directly because it causes all sorts
// of subtle issues with templates.
struct FVoid {};

// Indicates that the Pollable is not ready to produce data at the moment but
// will do so at a later date.
struct PendingPollResult {};

// Return value of Future<T>::Poll. Essentially a wrapper around std::variant<T,
// PendingPollResult> but C++11 compatibile and with higher level API.
template <typename T>
class FuturePollResult {
 public:
  using PollT = T;

  // Intentionally implicit to allow idiomatic returns.
  FuturePollResult(const PendingPollResult&) : state_(PollState::kPending) {}
  FuturePollResult(T item)
      : state_(PollState::kReady), item_(std::move(item)) {}

  // Returns whether the Future is still pending.
  bool IsPending() const { return state_ == PollState::kPending; }

  // The real value inside this result: requires !IsPending().
  T& item() { return this->item_.value(); }
  const T& item() const { return this->item_.value(); }

  // The real value inside this result: requires !IsPending().
  T* operator->() { return &item(); }
  const T* operator->() const { return &item(); }

 private:
  enum class PollState {
    kReady,
    kPending,
  };
  PollState state_;
  Optional<T> item_;
};

// Interface for implementing the Future<T>::Poll function.
//
// This is essentially a variant of the common PIMPL (pointer to impl) pattern
// used in C++ to allow having different implementations for Future<T>::Poll.
//
// We are using this instead of having an abstract function in Future to avoid
// having to wrap Future in unique_ptr everywhere it's used.
//
// We could have used std::function<Result(PollContext&)> but not all
// implementations of FuturePollable are copyable. If we had C++23, we could use
// std::move_only_function but we are some years from being able to do that.
template <typename T>
class FuturePollable {
 public:
  using PollT = T;

  virtual ~FuturePollable() = default;

  // Implementation of the Poll function of a Future: see Future documentation
  // for how this should be implemented.
  virtual FuturePollResult<T> Poll(PollContext&) = 0;
};

// Indicates that the Stream has been exhausted and no more values will be
// returned.
struct DonePollResult {};

// Return value of Stream<T>::Poll. Essentially a wrapper around std::variant<T,
// PendingPollResult, DonePollResult> but C++11 compatibile and with higher
// level API.
template <typename T>
class StreamPollResult {
 public:
  using PollT = T;

  // Intentionally implicit to allow idiomatic returns.
  StreamPollResult(const PendingPollResult&) : state_(PollState::kPending) {}
  StreamPollResult(const DonePollResult&) : state_(PollState::kDone) {}
  StreamPollResult(T item)
      : state_(PollState::kReady), item_(std::move(item)) {}

  // Returns whether the Stream is still pending.
  bool IsPending() const { return state_ == PollState::kPending; }

  // Returns whether the Stream is done.
  bool IsDone() const { return state_ == PollState::kDone; }

  // The real value inside this result: requires !IsPending() and !IsDone().
  T& item() { return this->item_.value(); }
  const T& item() const { return this->item_.value(); }

  // The real value inside this result: requires !IsPending() and !IsDone().
  T* operator->() { return &item(); }
  const T* operator->() const { return &item(); }

 private:
  enum class PollState {
    kReady,
    kPending,
    kDone,
  };
  PollState state_;
  Optional<T> item_;
};

// Interface for implementing the Stream<T>::Poll function.
//
// This is essentially analagous to FuturePollable<T> for streams: check the
// documentation of that class for why this exists.
template <typename T>
class StreamPollable {
 public:
  using PollT = T;

  virtual ~StreamPollable() = default;

  // Implementation of the Poll function of a Stream: see Stream documentation
  // for how this should be implemented.
  virtual StreamPollResult<T> PollNext(PollContext&) = 0;
};

// Context class passed to Pollable classes.
//
// Implementations of Pollable which simply wrap another Pollable will use
// this as an opaque parameter to pass on.
//
// "Source" pollables (i.e. Pollables dealing directly with FDs) should call
// |RegisterInterested| when the FD returns EAGAIN/EWOULDBLOCK with the
// PollContext passed in.
class PollContext {
 public:
  explicit PollContext(FlatSet<PlatformHandle>* interested_handles,
                       const FlatSet<PlatformHandle>* ready_handles)
      : interested_handles_(interested_handles),
        ready_handles_(ready_handles) {}

  PollContext(PollContext&&) = default;
  PollContext& operator=(PollContext&&) = default;

  void RegisterInterested(PlatformHandle handle) {
    interested_handles_->insert(handle);
  }
  void RegisterAllInterested(const FlatSet<PlatformHandle>& handles) {
    for (PlatformHandle handle : handles) {
      RegisterInterested(handle);
    }
  }
  const FlatSet<PlatformHandle>& ready_handles() const {
    return *ready_handles_;
  }

 private:
  PollContext(const PollContext&) = delete;
  PollContext& operator=(const PollContext&) = delete;

  FlatSet<PlatformHandle>* interested_handles_ = nullptr;
  const FlatSet<PlatformHandle>* ready_handles_ = nullptr;
};

// Evaluates |expr|, which should return a FuturePollResult. If IsPending is
// true, returns base::PendingPollResult().
#define ASSIGN_OR_RETURN_IF_PENDING_FUTURE(var, expr) \
  auto assign_and_return_if_poll_##var = (expr);      \
  do {                                                \
    if (assign_and_return_if_poll_##var.IsPending())  \
      return base::PendingPollResult();               \
  } while (0);                                        \
  auto var = std::move(assign_and_return_if_poll_##var.item())

// Evaluates |expr|, which should return a PollResult. If IsPending is
// true, returns base::PendingPollResult().
#define ASSIGN_OR_RETURN_IF_PENDING_STREAM(var, expr) \
  auto assign_and_return_if_poll_##var = (expr);      \
  do {                                                \
    if (assign_and_return_if_poll_##var.IsPending())  \
      return base::PendingPollResult();               \
  } while (0);                                        \
  auto var = std::move(assign_and_return_if_poll_##var)

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_H_
