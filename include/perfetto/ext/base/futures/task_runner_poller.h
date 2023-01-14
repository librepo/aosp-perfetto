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

#ifndef INCLUDE_PERFETTO_EXT_BASE_FUTURES_TASK_RUNNER_POLLER_H_
#define INCLUDE_PERFETTO_EXT_BASE_FUTURES_TASK_RUNNER_POLLER_H_

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/futures/future.h"
#include "perfetto/ext/base/futures/poll.h"
#include "perfetto/ext/base/futures/stream.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/weak_ptr.h"

namespace perfetto {
namespace base {

class TaskRunnerPoller {
 public:
  template <typename T, typename Function /* = void(T) */>
  static std::unique_ptr<TaskRunnerPoller> CreateAndStart(
      TaskRunner* task_runner,
      Future<T> future,
      Function on_complete) {
    auto res = std::move(future).ContinueWith([on_complete](T value) {
      on_complete(std::move(value));
      return nullopt;
    });
    return std::unique_ptr<TaskRunnerPoller>(
        new TaskRunnerPoller(task_runner, std::move(res)));
  }

  template <typename T, typename Function /* = void(T) */>
  static std::unique_ptr<TaskRunnerPoller> CreateAndStart(
      TaskRunner* task_runner,
      Stream<T> stream,
      Function on_each,
      std::function<void()> on_complete) {
    std::function<void(T)> on_each_std_fn = std::move(on_each);
    auto res = std::move(stream).Collect(
        ForEachCollector(std::move(on_each_std_fn), std::move(on_complete)));
    return std::unique_ptr<TaskRunnerPoller>(
        new TaskRunnerPoller(task_runner, std::move(res)));
  }

 private:
  void PollUntilFinish() {
    auto pre_poll_interested = std::move(interested_);
    interested_.clear();

    FuturePollResult<nullopt_t> res = future_.Poll(context_);
    if (!res.IsPending()) {
      return;
    }

    std::vector<PlatformHandle> to_change;

    to_change.resize(pre_poll_interested.size());
    std::set_difference(pre_poll_interested.begin(), pre_poll_interested.end(),
                        interested_.begin(), interested_.end(),
                        to_change.begin());

    for (PlatformHandle remove_fd : to_change) {
      task_runner_->RemoveFileDescriptorWatch(remove_fd);
    }

    to_change.resize(interested_.size());
    std::set_difference(interested_.begin(), interested_.end(),
                        pre_poll_interested.begin(), pre_poll_interested.end(),
                        to_change.begin());

    auto weak_this = weak_ptr_factory_.GetWeakPtr();
    for (PlatformHandle add_fd : to_change) {
      task_runner_->AddFileDescriptorWatch(add_fd, [weak_this, add_fd]() {
        if (!weak_this) {
          return;
        }
        weak_this->ready_ = {add_fd};
        weak_this->PollUntilFinish();
      });
    }
  }

  TaskRunnerPoller(TaskRunner* task_runner, Future<nullopt_t> future)
      : task_runner_(task_runner), future_(std::move(future)) {
    auto weak_this = weak_ptr_factory_.GetWeakPtr();
    task_runner->PostTask([weak_this] {
      if (!weak_this) {
        return;
      }
      weak_this->PollUntilFinish();
    });
  }

  TaskRunnerPoller(TaskRunnerPoller&&) = delete;
  TaskRunnerPoller& operator=(TaskRunnerPoller&&) = delete;

  TaskRunner* task_runner_;
  Future<nullopt_t> future_;

  FlatSet<PlatformHandle> interested_;
  FlatSet<PlatformHandle> ready_;

  PollContext context_{&interested_, &ready_};

  // Keep this last.
  WeakPtrFactory<TaskRunnerPoller> weak_ptr_factory_{this};
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_FUTURES_TASK_RUNNER_POLLER_H_
