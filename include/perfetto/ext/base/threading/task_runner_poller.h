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

#include <atomic>
#include <cstdint>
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
#include "perfetto/ext/base/threading/stream_combinators.h"
#include "perfetto/ext/base/threading/util.h"
#include "perfetto/ext/base/uuid.h"
#include "perfetto/ext/base/weak_ptr.h"

namespace perfetto {
namespace base {

// The bridge between the world of TaskRunners and the world of Futures/Streams.
//
// This class is responsible for "registering" the polling of a Future or Stream
// and using a base::TaskRunner to poll it to completion. The polling operation
// only occurs when an fd of interest for the Future/Stream is considered
// "readable" by the TaskRunner.
//
// The result(s) from the Future/Stream are through a base::Channel<T> which
// allows for "spawning" a Future from a background/IO thread onto the main
// event loop and receiving responses when they are available.
//
// Usage:
// ```
// // On the event loop
// base::UnixTaskRunner runner;
// base::TaskRunnerPoller poller(&runner);
//
// // On an another thread
// Stream<std::string> stream = MySpecialStreamFactory();
// auto handle = poller.Spawn(std::move(stream))
// ... = spawned.channel().ReadNonBlocking();
// ```
class TaskRunnerPoller {
 public:
  // A RAII object which keeps tracks the spawn of a Future/Stream on a
  // TaskRunnerPoller and makes the results of the poll available through a
  // channel.
  //
  // When this object is dropped, the backing Future/Stream will be cancelled as
  // soon as possible. In practice, the cancellation happens on the TaskRunner
  // thread so there can be some delay.
  template <typename T>
  class SpawnHandle {
   public:
    SpawnHandle(TaskRunnerPoller* poller,
                uint64_t id,
                std::shared_ptr<Channel<T>> channel)
        : poller_(poller), id_(std::move(id)), channel_(std::move(channel)) {}
    ~SpawnHandle() { poller_->PostErasePolledFuture(id_); }

    SpawnHandle(SpawnHandle&&) noexcept = default;
    SpawnHandle& operator=(SpawnHandle&&) noexcept = default;

    // Returns the channel from which the results of the Future/Stream will be
    // returned.
    base::Channel<T>* channel() const { return channel_.get(); }

   private:
    SpawnHandle(const SpawnHandle&) = delete;
    SpawnHandle& operator=(const SpawnHandle&) = delete;

    TaskRunnerPoller* poller_ = nullptr;
    uint64_t id_;
    std::shared_ptr<base::Channel<T>> channel_;
  };

  explicit TaskRunnerPoller(base::TaskRunner* task_runner);
  ~TaskRunnerPoller();

  // "Spawns" a Future<T> on this TaskRunnerPoller. See the documentation for
  // this class for what this means.
  template <typename T>
  PERFETTO_WARN_UNUSED_RESULT SpawnHandle<T> Spawn(
      std::function<Future<T>()> fn) {
    return SpawnStream<T>([fn]() { return base::StreamFromFuture(fn()); });
  }

  // "Spawns" a Stream<T> on this TaskRunnerPoller. See the documentation for
  // this class for what this means.
  template <typename T>
  PERFETTO_WARN_UNUSED_RESULT SpawnHandle<T> SpawnStream(
      std::function<Stream<T>()> fn) {
    auto weak_this = weak_ptr_factory_.GetWeakPtr();
    auto channel = std::make_shared<base::Channel<T>>(4);
    uint64_t id = id_counter_.fetch_add(1);
    task_runner_->PostTask([weak_this, id, fn = std::move(fn), channel]() {
      if (weak_this) {
        weak_this->CreatePolledFuture(
            id, weak_this->WriteStreamToChannel(fn(), channel));
      }
    });
    return SpawnHandle<T>(this, id, std::move(channel));
  }

 private:
  class PolledFuture;

  TaskRunnerPoller(TaskRunnerPoller&&) = delete;
  TaskRunnerPoller& operator=(TaskRunnerPoller&&) = delete;

  template <typename T>
  Stream<base::FVoid> WriteStreamToChannel(Stream<T> stream,
                                           std::shared_ptr<Channel<T>> c) {
    return std::move(stream)
        .MapFuture([c](T value) {
          return base::WriteChannelFuture(c.get(), std::move(value));
        })
        .Concat(base::OnDestroyStream<base::FVoid>([c]() { c->Close(); }));
  }

  void CreatePolledFuture(uint64_t id, Stream<base::FVoid> stream);
  void PostErasePolledFuture(uint64_t id);

  base::TaskRunner* task_runner_ = nullptr;
  std::atomic<uint64_t> id_counter_;
  FlatHashMap<uint64_t, std::unique_ptr<PolledFuture>> futures_;

  // Keep this last.
  WeakPtrFactory<TaskRunnerPoller> weak_ptr_factory_{this};
};

}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREADING_TASK_RUNNER_POLLER_H_
