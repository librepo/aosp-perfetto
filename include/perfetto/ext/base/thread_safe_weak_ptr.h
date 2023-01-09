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

#ifndef INCLUDE_PERFETTO_EXT_BASE_THREAD_SAFE_WEAK_PTR_H_
#define INCLUDE_PERFETTO_EXT_BASE_THREAD_SAFE_WEAK_PTR_H_

#include <atomic>
#include <memory>
#include <mutex>

namespace perfetto {
namespace base {

template <typename T>
class ThreadSafeWeakPtrFactory;

template <typename T>
class ThreadSafeWeakPtr {
 public:
  ThreadSafeWeakPtr(const ThreadSafeWeakPtr&) = default;
  ThreadSafeWeakPtr& operator=(const ThreadSafeWeakPtr&) = default;

  ThreadSafeWeakPtr(ThreadSafeWeakPtr&&) noexcept = default;
  ThreadSafeWeakPtr& operator=(ThreadSafeWeakPtr&&) noexcept = default;

  template <typename Fn>
  void LockAndExecuteIfValid(Fn&& fn) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    if (state_->ptr) {
      fn(state_->ptr);
    }
  }

 private:
  struct State {
    std::mutex mutex;
    T* ptr = nullptr;
  };

  friend class ThreadSafeWeakPtrFactory<T>;

  explicit ThreadSafeWeakPtr(std::shared_ptr<State> state)
      : state_(std::move(state)) {}

  std::shared_ptr<State> state_;
};

template <typename T>
class ThreadSafeWeakPtrFactory {
 public:
  ThreadSafeWeakPtrFactory() = default;

  explicit ThreadSafeWeakPtrFactory(T* ptr) : state_(new State()) {
    state_->ptr = ptr;
  }

  ThreadSafeWeakPtrFactory(ThreadSafeWeakPtrFactory&&) noexcept = default;
  ThreadSafeWeakPtrFactory& operator=(ThreadSafeWeakPtrFactory&&) noexcept =
      default;

  ~ThreadSafeWeakPtrFactory() {
    if (!state_) {
      return;
    }
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->ptr = nullptr;
  }

  ThreadSafeWeakPtr<T> GetWeakPtr() const {
    return ThreadSafeWeakPtr<T>(state_);
  }

 private:
  using State = typename ThreadSafeWeakPtr<T>::State;

  ThreadSafeWeakPtrFactory(const ThreadSafeWeakPtrFactory&) = delete;
  ThreadSafeWeakPtrFactory& operator=(const ThreadSafeWeakPtrFactory&) = delete;

  std::shared_ptr<State> state_;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREAD_SAFE_WEAK_PTR_H_
