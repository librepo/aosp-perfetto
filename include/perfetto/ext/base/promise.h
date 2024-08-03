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
#include <list>
#include <memory>
#include <mutex>
#include <type_traits>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"

namespace perfetto::base {

template <typename T>
class Future;

class PromiseResult {
 public:
  virtual ~PromiseResult();
};

// The continuation is a function that takes a ptr to the result.
// If the promise is rejected, the argument is nullptr.
template <typename T = PromiseResult>
using ContinuationFunction = std::function<void(T*)>;

namespace internal {

class Promise_ControlBlock {
 public:
  // TODO this should be done by a PromiseHandle because this is not destroyed
  // by RAII bcause it's kept referenced.
  Promise_ControlBlock();
  ~Promise_ControlBlock();

  void Resolve(std::unique_ptr<PromiseResult>);
  void Reject() { Resolve(nullptr); }
  void RegisterContinuation(ContinuationFunction<PromiseResult>);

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
  std::unique_ptr<PromiseResult> result_;
  ContinuationFunction<PromiseResult> continuation_;
};

}  // namespace internal

template <typename T>
class Future {
 public:
  explicit Future(std::shared_ptr<internal::Promise_ControlBlock> cb)
      : control_block_(std::move(cb)) {}

  // Allow move but not copy.
  Future(Future&&) noexcept = default;
  Future& operator=(Future&&) noexcept = default;

  template <typename F>
  void Then(F continuation) {
    control_block_->RegisterContinuation(
        [continuation = std::move(continuation)](PromiseResult* result) {
          continuation(static_cast<T*>(result));
        });
  }

 private:
  Future(const Future&) noexcept = delete;
  Future& operator=(const Future&) noexcept = delete;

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

  void Resolve(std::unique_ptr<T> result) {
    control_block_->Resolve(std::move(result));
  }

  void Reject() { control_block_->Reject(); }

  Future<T> GetFuture() { return Future<T>(control_block_); }

 private:
  Promise(const Promise&) noexcept = delete;
  Promise& operator=(const Promise&) noexcept = delete;

  std::shared_ptr<internal::Promise_ControlBlock> control_block_;
};

}  // namespace perfetto::base

#endif  // INCLUDE_PERFETTO_EXT_BASE_PROMISE_H_
