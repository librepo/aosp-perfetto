/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_THREAD_TASK_RUNNER_H_
#define INCLUDE_PERFETTO_EXT_BASE_THREAD_TASK_RUNNER_H_

#include <functional>
#include <memory>
#include <thread>

#include "perfetto/ext/base/unix_task_runner.h"

namespace perfetto {
namespace base {

// Primary thread constructs (& initializes) the object on the heap, then hands
// over the ownership to TTR's constructor. The PostTask of the initializer
// makes sure that the newly-spawned task thread sees the fully-constructed
// object. The task thread is responsible for freeing the pointer (and therefore
// destructing the object).
template <typename T>
class ThreadTaskRunnerWithState {
 public:
  static ThreadTaskRunnerWithState CreateAndStart(
      std::unique_ptr<T> state_to_adopt) {
    return ThreadTaskRunnerWithState<T>(std::move(state_to_adopt));
  }

  ThreadTaskRunnerWithState(std::unique_ptr<T> state_to_adopt) {
    std::mutex init_lock;
    std::condition_variable init_cv;

    T* raw_state = state_to_adopt.release();

    std::function<void(UnixTaskRunner*)> initializer =
        [this, raw_state, &init_lock, &init_cv](UnixTaskRunner* task_runner) {
          std::lock_guard<std::mutex> lock(init_lock);
          task_runner_ = task_runner;
          owned_state_ = raw_state;
          // Notify while still holding the lock, as init_cv ceases to exist as
          // soon as the main thread observes a non-null task_runner_, and it
          // can wake up spuriously (i.e. before the notify if we had unlocked
          // before notifying).
          init_cv.notify_one();
        };

    thread_ = std::thread(&ThreadTaskRunnerWithState<T>::RunTaskThread, this,
                          std::move(initializer));

    std::unique_lock<std::mutex> lock(init_lock);
    init_cv.wait(lock, [this] { return !!task_runner_; });
  }

  ThreadTaskRunnerWithState(const ThreadTaskRunnerWithState&) = delete;
  ThreadTaskRunnerWithState& operator=(const ThreadTaskRunnerWithState&) =
      delete;

  ThreadTaskRunnerWithState(ThreadTaskRunnerWithState&& other) noexcept
      : thread_(std::move(other.thread_)), task_runner_(other.task_runner_) {
    other.task_runner_ = nullptr;
  }

  ThreadTaskRunnerWithState& operator=(ThreadTaskRunnerWithState&& other) {
    this->~ThreadTaskRunnerWithState();
    new (this) ThreadTaskRunnerWithState(std::move(other));
    return *this;
  }

  ~ThreadTaskRunnerWithState() {
    if (task_runner_) {
      PERFETTO_CHECK(!task_runner_->QuitCalled());
      task_runner_->Quit();

      PERFETTO_DCHECK(thread_.joinable());
    }
    if (thread_.joinable())
      thread_.join();
  }

  UnixTaskRunner* get() const { return task_runner_; }

  T* state() { return owned_state_; }

 private:
  void RunTaskThread(std::function<void(UnixTaskRunner*)> initializer) {
    UnixTaskRunner task_runner;
    task_runner.PostTask(std::bind(std::move(initializer), &task_runner));
    task_runner.Run();

    // Destruct the object on the task thread.
    if (owned_state_)
      delete owned_state_;
  }

  std::thread thread_;
  T* owned_state_ = nullptr;
  UnixTaskRunner* task_runner_ = nullptr;
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREAD_TASK_RUNNER_H_
