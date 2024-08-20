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

#ifndef INCLUDE_PERFETTO_EXT_BASE_ASYNC_H_
#define INCLUDE_PERFETTO_EXT_BASE_ASYNC_H_

#include <stddef.h>

#include <list>
#include <memory>
#include <mutex>
#include <type_traits>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/base/time.h"

// Note for Daniele: if we do this, maybe we should find a better name than
// "AsyncTask". I don't know how to call "A class that can live on another
// thread that has a way to invoke methods to it (or in future send messages)
// via a handle"

// A set of utilities for message-passing automata for concurrency without
// shared state multi-threading.
//                                          +-------------------+
//                                        +-| AsyncHandle<Task> |
//           +--- unique_ptr -+           | +-------------------+
//           V                |           |
//   +-----------+     +--------------+   | +-------------------+
//   | AsyncTask | <-- | ControlBlock | <-+-| AsyncHandle<Task> |
//   +-----------+     +--------------+   | +-------------------+
//           |               ^    ^       |
//           +-- shared_ptr -+    |       | +-------------------+
//                                |       +-| AsyncHandle<Task> |
//                                |         +-------------------+
//                                |                 |
//                                +---- shared_ptr -+
namespace perfetto::base {

class AsyncTask_ControlBlock;

template <typename T>
class AsyncTask;

// Type-erased base class for AsyncTask<T>. This is purely to reduce binary size
// and avoid to put this in the templated AsyncTask<T>.
class AsyncTaskBase {
 protected:
  friend class AsyncHandleBase;
  friend class AsyncTask_ControlBlock;
  friend std::unique_ptr<AsyncTaskBase>::deleter_type;

  AsyncTaskBase();
  virtual ~AsyncTaskBase();

  // No move or copy.
  AsyncTaskBase(const AsyncTaskBase&) = delete;
  AsyncTaskBase& operator=(const AsyncTaskBase&) = delete;
  AsyncTaskBase(AsyncTaskBase&&) = delete;
  AsyncTaskBase& operator=(AsyncTaskBase&&) = delete;

  TaskRunner* task_runner() const;

  // Like TaskRunner::PostTask, but allows to safely capture [this] as
  // the task will be run only if the current AsyncTask is not terminated.
  void SelfPostTask(std::function<void()>);

  // ControlBlock and AsyncTask live on the same TaskRunner. If AsyncTask is
  // alive, then its control block must be alive too. The ControlBlock can
  // outlive the AsyncTask if there are handles around.
  std::shared_ptr<AsyncTask_ControlBlock> control_block_;
};

// The portion of an AsyncTask which outlives the task after its termination.
// This is decoupled from the lifetime of the actual AsyncTask for two reasons:
// 1) To make sure we can destroy the AsyncTask soon after its termination, and
//    not keep everything lingering until a handle has joined on it.
// 2) Because this class is accessed by different threads, while AsyncTask
//    lives entirely on the thread where it was initially created.
class AsyncTask_ControlBlock {
 public:
  // Creates an empty control block. Use Attach() to attach to an AsyncTask.
  AsyncTask_ControlBlock();

  // The ControlBlock can be destroyed on any thread because it's used via
  // shared_ptr and is referenced by AsyncHandle that can live anywhere.
  ~AsyncTask_ControlBlock();

  // Attaches the ControlBlock to a task running on the given TaskRunner.
  // Attach can work in two modes:
  // - Owned (when using CreateNew()): both the raw and unique_ptr point to the
  //   same object.
  // - Non-owned (when using AttachInstance()): something else owns the
  //   lifecycle of the AsyncTask. The unique_ptr is null and only the raw ptr
  //   is set.
  // Note for Daniele, I think for your CLs you only care about the non-owned
  // mode.
  void Attach(TaskRunner*, AsyncTaskBase*, std::unique_ptr<AsyncTaskBase>);

  // In owned mode it must be called by the AsyncTask to self-terminate.
  // In non-owned mode this is not necessary as the AsyncTask dtor calls this.
  void Terminate();

  // This function is called only by AsyncHandle to implement
  // Send/Invoke/PostTask. `f` is guaranteed to run only when the ControlBlock
  // is attached to a valid AsyncTask. However, the passed `f` needs to check
  // that the task has not terminated in the meanwhile.
  // TODO: I could do the `f` is_attached() check in the .cc file. That can
  // avoid a bunch of inline checks below from the call sites. Figure out later.
  // Can be called from any thread.
  void EnqueueTask(std::function<void()> f, uint32_t delay_ms = 0);

  AsyncTaskBase* instance() const {
    PERFETTO_DCHECK(instance_);
    return instance_;
  }

  bool is_attached() {
    PERFETTO_DCHECK(!task_runner_ || task_runner_->RunsTasksOnCurrentThread());
    return state_ == kAttached;
  }

  TaskRunner* task_runner() const { return task_runner_; }
  bool owns_lifecycle_of_task() const { return !!instance_owned_; }

 private:
  AsyncTask_ControlBlock(const AsyncTask_ControlBlock&) = delete;
  AsyncTask_ControlBlock& operator=(const AsyncTask_ControlBlock&) = delete;
  AsyncTask_ControlBlock(AsyncTask_ControlBlock&&) = delete;
  AsyncTask_ControlBlock& operator=(AsyncTask_ControlBlock&&) = delete;

  // Can be null if terminated or detached.
  // If set, then also `task_runner_` must be set.
  enum State { kDetached = 0, kAttached, kTerminated };

  // This mutex guards changes to the `state_` against other threads invoking
  // thread-safe methods like EnqueueTask, which depend on the state.
  std::mutex mutex_;

  // Any changes to `state_` must happen on `task_runner_` and hold `mutex_`.
  State state_ = kDetached;
  TaskRunner* task_runner_ = nullptr;  // Where the AsyncTask lives.

  // instance_ and instance_owned_ always point to the same object. The only
  // exception is the cases when instance_owned_ is nullptr, where the lifecycle
  // of the AsyncTask is owned explicitly outside and not via CreateNew().
  AsyncTaskBase* instance_ = nullptr;
  std::unique_ptr<AsyncTaskBase> instance_owned_;

  // Used only when `state_` == kDetached and new messages come in.
  struct QueuedTask {
    std::function<void()> task;
    int64_t deadline_ms = 0;  // 0: immediate task; future: GetWallTimeMs() + X.
  };
  std::list<QueuedTask> task_queue_detached_;
};

// A handle to AsyncTask(s). It decouples the lifetie of the AsyncTask and its
// clients. It allows to send messages and retrieve the result of an AsyncTask
// dealing with the fact that meanwhile the AsyncTask has been destroyed.
template <typename T>
class AsyncHandle {
 public:
  // Creates a handle to a detached ControlBlock (i.e. a ControlBlock that has
  // no task attached to it yet). This is useful in two cases:
  // - The trivial case when an empty AsyncHandle is created as a member field
  //   of a struct and populated later. In this case the detached CB is useless
  //   and could be just nullptr.
  // - The case where the handle is passed as an argument of a message to
  //   another AsyncTask B, and B spawns a new AsyncTask C and attaches the
  //   passed handle to C. This is used to request services to another task and
  //   be able to retrieve their results.
  AsyncHandle() : control_block_(new AsyncTask_ControlBlock()) {}

  explicit AsyncHandle(std::shared_ptr<AsyncTask_ControlBlock> cb)
      : control_block_(std::move(cb)) {
    static_assert(std::is_base_of_v<AsyncTaskBase, T>);
  }

  // Allow copy and move of handles.
  AsyncHandle(const AsyncHandle&) noexcept = default;
  AsyncHandle& operator=(const AsyncHandle&) noexcept = default;
  AsyncHandle(AsyncHandle&&) noexcept = default;
  AsyncHandle& operator=(AsyncHandle&&) noexcept = default;

  // TODO: Notes for Daniele, two options here.
  // Option 1: Invoke which takes a &Class::Member + args.

  template <typename... Args>
  void Invoke(void (T::*func)(Args...), Args&&... args) {
    // Wrap the member function and its arguments into a std::function
    std::function<void()> task =
        std::bind(func, static_cast<T*>(control_block_->instance()),
                  std::forward<Args>(args)...);

    control_block_->EnqueueTask([control_block = control_block_, task]() {
      // This task runs on the same thread of AsyncTask and its
      // ControlBlock. We need this check because the AsyncTask might be
      // destroyed in between the call to EnqueueTask and the moment when
      // this task is invoked.
      if (control_block->is_attached())
        task();
    });
  }

  // Option 2: Just a PostTask that guarantees that the task is run only if
  // the target is alive.
  void PostTask(std::function<void()> task) {
    control_block_->EnqueueTask([control_block = control_block_, task]() {
      if (control_block->is_attached())
        task();
    });
  }

  // Option 3: Like option 2 but the caller takes a "thiz" argument rather than
  // capturing the object implicily.
  void PostTask(std::function<void(T*)> task) {
    control_block_->EnqueueTask([control_block = control_block_, task]() {
      if (control_block->is_attached())
        task(static_cast<T*>(control_block->instance()));
    });
  }

  // This is only for Option 2. I'd really not like to expose this honestly
  // because can be misuses and tirgger bugs.
  T* get() const {
    PERFETTO_DCHECK(is_attached());
    PERFETTO_DCHECK(control_block_->task_runner()->RunsTasksOnCurrentThread());
    return static_cast<T*>(control_block_->instance());
  }

  bool is_attached() const {
    return control_block_ && control_block_->is_attached();
  }

  std::shared_ptr<AsyncTask_ControlBlock> control_block() {
    return control_block_;
  }

  // For using with set / map / unordered_map .
  bool operator==(const AsyncHandle<T>& other) const {
    return other.control_block_ == control_block_;
  }
  bool operator!=(const AsyncHandle<T>& other) const {
    return !(*this == other);
  }
  bool operator<(const AsyncHandle<T>& other) const {
    return reinterpret_cast<uintptr_t>(control_block_.get()) <
           reinterpret_cast<uintptr_t>(other.control_block_.get());
  }

 private:
  // Make AsyncHandle<X> friend of AsyncHandle<Y> for any X and Y. This is
  // needed for the EnqueueTerminationTask() logic in SendWithReply().
  template <typename X>
  friend class AsyncHandle;

  std::shared_ptr<AsyncTask_ControlBlock> control_block_;
};

template <typename T>
class AsyncTask : public AsyncTaskBase {
 public:
  static AsyncHandle<T> CreateNew(TaskRunner* task_runner) {
    return CreateInternal(task_runner,
                          std::make_shared<AsyncTask_ControlBlock>());
  }

  // Creates a new AsyncTask attaching it to the control block of the passed
  // handle.
  static AsyncHandle<T> CreateNew(TaskRunner* task_runner,
                                  AsyncHandle<T> detached_handle) {
    PERFETTO_DCHECK(detached_handle.control_block());
    return CreateInternal(task_runner, detached_handle.control_block());
  }

  // (Unmanaged lifecycle case) Creates an AsyncHandle from an existing
  // instance. The caller is responsible for taking care of destroying the
  // `task` on the `task_runner`. Terminate() can be called before the
  // destruction. If not called, any handle.Then() continuation will stay
  // unresolved.
  // TODO(primiano): we could avoid the latter edge case by making the
  // continuation arg optional. As a matter of facts, however, the only case
  // when we are planning to use this is for Consumer and Producer tasks (where
  // the IPC layer owns the lifecycle of the Endpoint obj) for which the return
  // message is just void (i.e. nobody awaits for its result).
  static AsyncHandle<T> AttachInstance(TaskRunner* task_runner,
                                       AsyncTask* task) {
    PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
    PERFETTO_CHECK(!task->control_block_);
    auto control_block = std::make_shared<AsyncTask_ControlBlock>();
    control_block->Attach(task_runner, task, nullptr);
    task->control_block_ = control_block;
    return AsyncHandle<T>(control_block);
  }

 protected:
  using AsyncTaskBase::SelfPostTask;

  AsyncHandle<T> GetHandleToSelf() { return AsyncHandle<T>(control_block_); }

  base::TaskRunner* task_runner() { return control_block_->task_runner(); }

  void Terminate() { control_block_->Terminate(); }

 private:
  static AsyncHandle<T> CreateInternal(
      TaskRunner* task_runner,
      std::shared_ptr<AsyncTask_ControlBlock> control_block) {
    AsyncHandle<T> handle(control_block);
    task_runner->PostTask(
        [task_runner, control_block = std::move(control_block)] {
          PERFETTO_DCHECK(!control_block->is_attached());
          std::unique_ptr<T> async_task = std::make_unique<T>();
          async_task->control_block_ = control_block;
          control_block->Attach(task_runner, async_task.get(),
                                std::move(async_task));
        });
    return handle;
  }
};

}  // namespace perfetto::base

#endif  // INCLUDE_PERFETTO_EXT_BASE_ASYNC_H_
