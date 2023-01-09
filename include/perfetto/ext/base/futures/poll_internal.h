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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_INTERNAL_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_INTERNAL_H_

#include <variant>

#include "perfetto/base/flat_set.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/ext/base/optional.h"

namespace perfetto {
namespace base {

enum class PollState {
  kReady,
  kPending,
};

struct PendingPollResult {};
struct DonePollResult {};

template <typename T>
struct StreamResult {
 public:
  using Item = T;

  explicit StreamResult(std::variant<T, DonePollResult> item)
      : item_(std::move(item)) {}
  bool IsDone() const { return std::holds_alternative<DonePollResult>(item_); }
  T& item() { return std::get<T>(item_); }

 private:
  std::variant<T, DonePollResult> item_;
};

template <typename T>
class BasePollResult {
 public:
  using Item = T;

  T* operator->() { return &item_.value(); }
  const T* operator->() const { return &item_.value(); }

  T& item() { return item_.value(); }
  bool IsPending() const { return state_ == PollState::kPending; }

 protected:
  BasePollResult(PollState state, base::Optional<T> item)
      : state_(state), item_(std::move(item)) {}

  BasePollResult(BasePollResult&&) noexcept = default;
  BasePollResult& operator=(BasePollResult&&) noexcept = default;

  PollState state_;
  Optional<T> item_;
};

template <typename T>
class PollResult : public BasePollResult<T> {
 public:
  // NOLINTNEXTLINE(google-explicit-constructor)
  PollResult(PendingPollResult)
      : BasePollResult<T>(PollState::kPending, base::nullopt) {}

  // NOLINTNEXTLINE(google-explicit-constructor)
  PollResult(T item) : BasePollResult<T>(PollState::kReady, std::move(item)) {}
};

template <typename T>
class PollResult<StreamResult<T>> : public BasePollResult<StreamResult<T>> {
 public:
  // NOLINTNEXTLINE(google-explicit-constructor)
  PollResult(PendingPollResult)
      : BasePollResult<StreamResult<T>>(PollState::kPending, base::nullopt) {}

  // NOLINTNEXTLINE(google-explicit-constructor)
  PollResult(DonePollResult)
      : BasePollResult<StreamResult<T>>(
            PollState::kReady,
            base::make_optional(StreamResult<T>(DonePollResult()))) {}

  // NOLINTNEXTLINE(google-explicit-constructor)
  PollResult(T item)
      : BasePollResult<StreamResult<T>>(
            PollState::kReady,
            base::make_optional(StreamResult<T>(std::move(item)))) {}

  bool IsDone() const {
    return this->state_ == PollState::kReady && this->item_->IsDone();
  }
};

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

  FlatSet<PlatformHandle>* interested_handles_;
  const FlatSet<PlatformHandle>* ready_handles_;
};

template <typename T, typename Result = T>
class Pollable {
 public:
  using PollableItem = T;

  Pollable() = default;

  Pollable(Pollable&&) noexcept = default;
  Pollable& operator=(Pollable&&) noexcept = default;

  virtual ~Pollable() = default;

  virtual PollResult<Result> Poll(PollContext&) = 0;

  PendingPollResult PendingHandle(PollContext& context, PlatformHandle handle) {
    context.RegisterInterested(handle);
    return PendingPollResult();
  }
};

template <typename T>
using StreamPollable = Pollable<T, StreamResult<T>>;

// TOOD(lalitm): if performance becomes a problem, this can be changed to
// something more efficient e.g. either storage in a stack allocated buffer
// or with bump-pointer allocation. With the current usage this just doesn't
// seem important enough to invest time into.
template <typename T>
using ErasedPollableStorage = std::unique_ptr<T>;

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_POLL_INTERNAL_H_
