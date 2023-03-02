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

#ifndef INCLUDE_PERFETTO_EXT_BASE_THREADING_TASK_RUNNER_POLLER_H_
#define INCLUDE_PERFETTO_EXT_BASE_THREADING_TASK_RUNNER_POLLER_H_

#include <functional>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "perfetto/base/compiler.h"
#include "perfetto/base/flat_set.h"
#include "perfetto/base/platform_handle.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/event_fd.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/threading/channel.h"
#include "perfetto/ext/base/threading/future.h"
#include "perfetto/ext/base/threading/poll.h"
#include "perfetto/ext/base/threading/stream.h"
#include "perfetto/ext/base/threading/util.h"
#include "perfetto/ext/base/uuid.h"
#include "perfetto/ext/base/weak_ptr.h"

namespace perfetto {
namespace base {
namespace internal {
class PolledFuture {
 public:
  explicit PolledFuture(base::TaskRunner* task_runner, Future<FVoid> future)
      : task_runner_(task_runner), future_(std::move(future)) {
    PERFETTO_DCHECK(task_runner_->RunsTasksOnCurrentThread());
    PollUntilFinish();
  }

  ~PolledFuture() {
    PERFETTO_DCHECK_THREAD(thread_checker);
    ClearFutureAndWatches(interested_);
  }

 private:
  void PollUntilFinish() {
    PERFETTO_DCHECK(task_runner_->RunsTasksOnCurrentThread());

    auto pre_poll_interested = std::move(interested_);
    interested_.clear();

    FuturePollResult<FVoid> res = future_->Poll(&context_);
    if (!res.IsPending()) {
      ClearFutureAndWatches(pre_poll_interested);
      return;
    }

    for (PlatformHandle fd : SetDifference(pre_poll_interested, interested_)) {
      task_runner_->RemoveFileDescriptorWatch(fd);
    }

    auto weak_this = weak_ptr_factory_.GetWeakPtr();
    for (PlatformHandle fd : SetDifference(interested_, pre_poll_interested)) {
      task_runner_->AddFileDescriptorWatch(fd, [weak_this, fd]() {
        if (!weak_this) {
          return;
        }
        weak_this->ready_ = {fd};
        weak_this->PollUntilFinish();
      });
    }
  }

  void ClearFutureAndWatches(FlatSet<PlatformHandle> interested) {
    future_ = base::nullopt;
    for (PlatformHandle fd : interested) {
      task_runner_->RemoveFileDescriptorWatch(fd);
    }
    interested_.clear();
    ready_.clear();
  }

  static std::vector<PlatformHandle> SetDifference(
      const FlatSet<PlatformHandle>& f,
      const FlatSet<PlatformHandle>& s) {
    std::vector<PlatformHandle> out(f.size());
    auto it = std::set_difference(f.begin(), f.end(), s.begin(), s.end(),
                                  out.begin());
    out.resize(static_cast<size_t>(std::distance(out.begin(), it)));
    return out;
  }

  base::TaskRunner* task_runner_ = nullptr;

  base::Optional<Future<FVoid>> future_;
  FlatSet<PlatformHandle> interested_;
  FlatSet<PlatformHandle> ready_;
  PollContext context_{&interested_, &ready_};

  PERFETTO_THREAD_CHECKER(thread_checker)

  // Keep this last.
  WeakPtrFactory<PolledFuture> weak_ptr_factory_{this};
};

class AllVoidCollector : public Collector<base::FVoid, base::FVoid> {
 public:
  Optional<base::FVoid> OnNext(base::FVoid) override { return nullopt; }
  base::FVoid OnDone() override { return base::FVoid(); }
};
}  // namespace internal

class TaskRunnerPoller {
 public:
  template <typename T>
  class Spawned {
   public:
    Spawned(TaskRunnerPoller* poller,
            std::string id,
            std::shared_ptr<Channel<T>> channel)
        : poller_(poller), id_(std::move(id)), channel_(std::move(channel)) {}
    ~Spawned() { poller_->DestroyAndJoin(id_); }

    Spawned(Spawned&&) noexcept = default;
    Spawned& operator=(Spawned&&) noexcept = default;

    base::Channel<T>* channel() const { return channel_.get(); }

   private:
    Spawned(const Spawned&) = delete;
    Spawned& operator=(const Spawned&) = delete;

    TaskRunnerPoller* poller_ = nullptr;
    std::string id_;
    std::shared_ptr<base::Channel<T>> channel_;
  };

  explicit TaskRunnerPoller(base::TaskRunner* task_runner)
      : task_runner_(task_runner) {}
  ~TaskRunnerPoller() { PERFETTO_CHECK(futures_.size() == 0); }

  template <typename T>
  PERFETTO_WARN_UNUSED_RESULT Spawned<T> Spawn(std::function<Future<T>()> fn) {
    return SpawnStream<T>(
        [fn = std::move(fn)]() { return base::StreamFromFuture(fn()); });
  }

  template <typename T>
  PERFETTO_WARN_UNUSED_RESULT Spawned<T> SpawnStream(
      std::function<Stream<T>()> fn) {
    std::string id = base::Uuidv4().ToPrettyString();
    auto weak_this = weak_ptr_factory_.GetWeakPtr();
    auto channel = std::make_shared<base::Channel<T>>(8);
    task_runner_->PostTask([weak_this, id, fn = std::move(fn), channel]() {
      if (!weak_this) {
        return;
      }
      auto res = fn().Map([channel](T value) {
                       return base::WriteChannelFuture(channel.get(),
                                                       std::move(value));
                     })
                     .Concat(base::OnDestroyStream<base::FVoid>(
                         [channel]() { channel->Close(); }))
                     .template Collect<base::FVoid>(
                         std::make_unique<internal::AllVoidCollector>());
      auto it_and_inserted = weak_this->futures_.Insert(
          id, std::make_unique<internal::PolledFuture>(weak_this->task_runner_,
                                                       std::move(res)));
      PERFETTO_CHECK(it_and_inserted.second);
    });
    return Spawned<T>(this, id, std::move(channel));
  }

 private:
  TaskRunnerPoller(TaskRunnerPoller&&) = delete;
  TaskRunnerPoller& operator=(TaskRunnerPoller&&) = delete;

  void DestroyAndJoin(const std::string& id) {
    auto weak_this = weak_ptr_factory_.GetWeakPtr();
    base::EventFd event_fd;
    task_runner_->PostTask([weak_this, id, &event_fd]() {
      if (weak_this) {
        weak_this->futures_.Erase(id);
      }
      event_fd.Notify();
    });
    WaitForFd(event_fd.fd());
  }

  base::TaskRunner* task_runner_ = nullptr;
  FlatHashMap<std::string, std::unique_ptr<internal::PolledFuture>> futures_;

  // Keep this last.
  WeakPtrFactory<TaskRunnerPoller> weak_ptr_factory_{this};
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREADING_TASK_RUNNER_POLLER_H_
