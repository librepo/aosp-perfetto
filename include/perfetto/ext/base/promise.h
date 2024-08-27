/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_PROMISE_H_
#define INCLUDE_PERFETTO_EXT_BASE_PROMISE_H_

#include <stddef.h>

#include <functional>
#include <future>
#include <list>
#include <memory>
#include <mutex>
#include <type_traits>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"

namespace perfetto::base {

// TODO do we need a way to tie promise rejection to AsycnTask termination?

// The continuation is a function that takes a ptr to the result.
// If the promise is rejected, the argument is nullptr.
// We use packaged_task as an alternative to move_only_function, which is
// available only in C++23.
template <typename T>
using ContinuationFunction = std::packaged_task<void(T)>;

namespace internal {

using DeleterType = void (*)(void*);
void NullDeleter(void*);

inline std::unique_ptr<void, DeleterType> EmptyUptr() {
  return std::unique_ptr<void, DeleterType>(nullptr, &NullDeleter);
}

using TypeErasedUptr = std::unique_ptr<void, DeleterType>;

// Primary template for PromiseResult
template <typename T, typename Enable = void>
struct PromiseResultHelper {
  using type = std::unique_ptr<T>;
};

// Specialization for void
template <typename T>
struct PromiseResultHelper<T, std::enable_if_t<std::is_void_v<T>>> {
  using type = bool;
};
}  // namespace internal

// The result of a Promise, that is, the argument that the Then() conntinuation
// function is expected to take is:
// A unique_ptr<T> for every T != void, where the ptr is null in case of Reject.
// A bool if T == void, to distinguish between Resolve and Reject.
template <typename T>
using PromiseResult = typename internal::PromiseResultHelper<T>::type;

namespace internal {
class Promise_ControlBlock {
 public:
  Promise_ControlBlock();
  ~Promise_ControlBlock();

  void Resolve(std::unique_ptr<void, DeleterType>);
  void Reject() { Resolve(EmptyUptr()); }
  void RegisterContinuation(ContinuationFunction<void*>);

 private:
  // Make Future<X> friend of Future<Y> for any X and Y. For type erasure.
  template <typename U>
  friend class Future;

  enum State { kUnresolved = 0, kReady, kReleased };

  Promise_ControlBlock(Promise_ControlBlock&&) noexcept = delete;
  Promise_ControlBlock& operator=(Promise_ControlBlock&&) noexcept = delete;
  Promise_ControlBlock(const Promise_ControlBlock&) noexcept = delete;
  Promise_ControlBlock& operator=(const Promise_ControlBlock&) noexcept =
      delete;

  void InvokeContinuationLocked(std::unique_lock<std::mutex>);

  std::mutex mutex_;
  State state_ = kUnresolved;
  TypeErasedUptr result_;
  ContinuationFunction<void*> continuation_;
};

}  // namespace internal

template <typename T, typename Enable = void>
class Future;

// Generic version for T != void. The Then signature is
// void(std::unique_ptr<T>).
// Where the unique_ptr is nullptr if rejected.
template <typename T>
class Future<T, std::enable_if_t<!std::is_void_v<T>>> {
 public:
  explicit Future(std::shared_ptr<internal::Promise_ControlBlock> cb)
      : control_block_(std::move(cb)) {}

  template <typename F>
  void Then(F continuation) const {
    control_block_->RegisterContinuation(ContinuationFunction<void*>(
        [continuation = std::move(continuation)](void* result) mutable {
          continuation(std::unique_ptr<T>(static_cast<T*>(result)));
        }));
  }

 private:
  std::shared_ptr<internal::Promise_ControlBlock> control_block_;
};

// Specialization for T=void (Promises without an actual result).
// The continuation must have a signature: void(bool resolved).
template <>
class Future<void> {
 public:
  explicit Future(std::shared_ptr<internal::Promise_ControlBlock> cb)
      : control_block_(std::move(cb)) {}

  template <typename F>
  void Then(F continuation) const {
    control_block_->RegisterContinuation(ContinuationFunction<void*>(
        [continuation = std::move(continuation)](void* result) mutable {
          continuation(result != nullptr);
        }));
  }

 private:
  std::shared_ptr<internal::Promise_ControlBlock> control_block_;
};

template <typename T>
class Promise {
 public:
  explicit Promise() : control_block_(new internal::Promise_ControlBlock()) {}

  explicit Promise(std::shared_ptr<internal::Promise_ControlBlock> cb)
      : control_block_(std::move(cb)) {}

  ~Promise() {
    if (control_block_)  // Can be empty after std::move().
      control_block_->Reject();
  }

  // Allow move but not copy.
  Promise(Promise&&) noexcept = default;
  Promise& operator=(Promise&&) noexcept = default;

  template <
      typename U = T,
      typename std::enable_if_t<!std::is_void_v<U> && std::is_same_v<U, T>,
                                bool> = true>
  void Resolve(U result) const {
    control_block_->Resolve(std::unique_ptr<void, internal::DeleterType>(
        new T(std::move(result)), [](void* x) { delete static_cast<T*>(x); }));
  }

  // Specialization for T = void
  template <typename U = T,
            typename std::enable_if_t<std::is_void_v<U>, bool> = true>
  void Resolve() const {
    control_block_->Resolve(internal::TypeErasedUptr(
        reinterpret_cast<void*>(-1), &internal::NullDeleter));
  }

  // Like Resolve() but takes a unique_ptr to T rather than a T. This is slighly
  // more efficient (albeit a bit less ergonomic) as it avoids a new instance
  // + std::move(). It should be used only in cases when T has an expensive
  // move-operator and the calling site can create a unique_ptr to it in the
  // first place.
  // void Resolve(std::unique_ptr<T> result) {
  //   control_block_->Resolve(std::unique_ptr<void, internal::DeleterType>(
  //       result.release(), [](void* x) { delete static_cast<T*>(x); }));
  // }

  void Reject() const { control_block_->Reject(); }

  Future<T> GetFuture() const { return Future<T>(control_block_); }

 private:
  Promise(const Promise&) noexcept = delete;
  Promise& operator=(const Promise&) noexcept = delete;

  std::shared_ptr<internal::Promise_ControlBlock> control_block_;
};

// Join logic

namespace internal {

template <typename T>
class PromiseJoinHelper {
 public:
  using ResultList = std::list<PromiseResult<T>>;

  explicit PromiseJoinHelper(size_t num_res) : num_res_(num_res) {}
  Future<ResultList> GetFuture() { return promise_.GetFuture(); }

  void OnResult(PromiseResult<T> res) {
    std::unique_lock<std::mutex> lock(mutex_);
    results_.emplace_back(std::move(res));
    if (results_.size() == num_res_) {
      auto results = std::move(results_);
      auto promise = std::move(promise_);
      lock.unlock();
      promise.Resolve(std::move(results));
    }
  }

 private:
  const size_t num_res_ = 0;
  std::mutex mutex_;
  Promise<ResultList> promise_;
  ResultList results_;
};

}  // namespace internal

template <typename T>
Future<std::list<PromiseResult<T>>> PromiseJoin(std::list<Future<T>> futures) {
  auto jh = std::make_shared<internal::PromiseJoinHelper<T>>(futures.size());
  for (Future<T>& f : futures) {
    f.Then([jh](PromiseResult<T> res) { jh->OnResult(std::move(res)); });
  }
  return jh->GetFuture();
}

}  // namespace perfetto::base

#endif  // INCLUDE_PERFETTO_EXT_BASE_PROMISE_H_
