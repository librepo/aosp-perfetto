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

#ifndef SRC_TRACING_SERVICE_ASYNC_H_
#define SRC_TRACING_SERVICE_ASYNC_H_

#include <stddef.h>

#include <list>
#include <memory>
#include <type_traits>
#include <variant>

// TODO fwd declare.
#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/thread_checker.h"

// A note on TaskRunner*: should we keep using TaskRunner* (and assume they are
// long lived) or should we create a TaskRunnerProxy which decouples lifetime?
// IMHO we should stick with TaskRunner* and mandate long-life. Why?
// - Because in practice we'll probably only have 2 long-lived
//   threads in traced, so this is enough.
// - Doing otherwise opens a dilemma: if a thread can be ephemeral and
//   die all of a sudden, how and when do we destroy the objects that live on
//   that thread? Or are we going to leak them? If we go there, then we need to
//   add some TaskRunner::OnBeforeTerminate and register the destruction of
//   all the AsyncTasks. But then we get into destruction order, deps etc.
//   It's frankly a lot of extra cognitive complexity.

namespace perfetto {

namespace base {
class TaskRunner;
}

class AsyncMessageBase {
 public:
  virtual ~AsyncMessageBase();
};

class AsyncTask_ControlBlock;

class AsyncTaskBase {
 protected:
  friend class AsyncHandleBase;
  friend class AsyncTask_ControlBlock;
  friend std::unique_ptr<AsyncTaskBase>::deleter_type;

  AsyncTaskBase() = default;
  virtual ~AsyncTaskBase();

  // No move or copy.
  AsyncTaskBase(const AsyncTaskBase&) = delete;
  AsyncTaskBase& operator=(const AsyncTaskBase&) = delete;
  AsyncTaskBase(AsyncTaskBase&&) = delete;
  AsyncTaskBase& operator=(AsyncTaskBase&&) = delete;


  // TODO should this be a naked ptr?
  std::shared_ptr<AsyncTask_ControlBlock> control_block_;
};

// The portiong of an AsyncTask which outlives it.
// It mainly holds the return value, so AsyncHandle(s) can later join on it.
// This class is accessed by different threads and need to be thread safe.
class AsyncTask_ControlBlock {
 public:
  AsyncTask_ControlBlock() = default;  // Detached mode.
  AsyncTask_ControlBlock(std::unique_ptr<AsyncTaskBase> task,
                         base::TaskRunner* task_runner) {
    Attach(std::move(task), task_runner);
  }

  // Can be destroyed on any thread, but we need to ensure that the
  // destruction of the result happens on the same thread of the original
  // AsyncTask.
  // TODO outline and move to .cc
  ~AsyncTask_ControlBlock() {
    // TODO call Terminate? When can this happen? Depends on whether AsyncTAsk
    // has a refptr or raw ptr to ControlBlock.
    AsyncMessageBase* result = result_.release();
    if (result && task_runner_)
      task_runner_->PostTask([result] { delete result; });
  }

  void Attach(std::unique_ptr<AsyncTaskBase> task,
              base::TaskRunner* task_runner) {
    PERFETTO_DCHECK(task && task_runner);
    PERFETTO_DCHECK(!task_ && !task_runner_);
    PERFETTO_DCHECK_THREAD(thread_checker_);
    PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
    task_runner_ = task_runner;
    task_ = std::move(task);
    state_ = kAttached;
    while (!task_queue_detached_.empty()) {
      task_runner_->PostTask(std::move(task_queue_detached_.front()));
      task_queue_detached_.pop_front();
    }
  }

  // Can be called from any thread.
  void Await(
      std::function<void(std::unique_ptr<AsyncMessageBase>)> continuation) {
    // TODO mutex
    await_continuation_ = std::move(continuation);
    MaybeDispatchResult();
  }

  // Terminate() is called:
  // - Explicitly by the AsyncTask, when it reaches completion.
  // - TODO: Implicitly when all AsyncHandle have been destroyed. reason on
  // this.
  void Terminate(std::unique_ptr<AsyncMessageBase> result) {
    PERFETTO_DCHECK_THREAD(thread_checker_);
    PERFETTO_DCHECK(result && !result_);
    result_ = std::move(result);
    state_ = kTerminated;
    task_runner_->PostTask([task = task_.release()] {
      task->control_block_.reset();
      delete task;
    });
    MaybeDispatchResult();
  }

  // `f` is guaranteed to run only when the ControlBlock is attached to a
  // valid AsyncTask (i.e. the function can assume task() will be non-null).
  // Can be called from any thread.
  void EnqueueTask(std::function<void()> f) {
    // TODO mutex.
    if (state_ == kAttached) {
      task_runner_->PostTask(std::move(f));
    } else if (state_ == kDetached) {
      task_queue_detached_.emplace_back(std::move(f));
    }
    // Drop the message silently if terminated.
  }

  AsyncTaskBase* task() const {
    PERFETTO_DCHECK(!!task_);
    return task_.get();
  }

 private:
  void MaybeDispatchResult() {
    // TODO mutex?
    if (result_ && await_continuation_) {
      await_continuation_(std::move(result_));
      await_continuation_ = nullptr;
    }
  }

  // Can be null if terminated or detached.
  // If set, then also `task_runner_` must be set.
  enum State { kDetached = 0, kAttached, kTerminated };

  base::ThreadChecker thread_checker_;
  std::unique_ptr<AsyncTaskBase> task_;
  base::TaskRunner* task_runner_ = nullptr;  // Where the AsyncTask lives.
  State state_ = kDetached;

  // Used only when the ControlBlock is not yet attached to a task and new
  // messages come in.
  std::list<std::function<void()>> task_queue_detached_;

  std::unique_ptr<AsyncMessageBase> result_;
  std::function<void(std::unique_ptr<AsyncMessageBase>)> await_continuation_;
};

// TODO unclear if we need this class after all. Not sure ther will be any case
// of type erasue or outlining needed.
class AsyncHandleBase {
 protected:
  explicit AsyncHandleBase(std::shared_ptr<AsyncTask_ControlBlock> cb)
      : control_block_(std::move(cb)) {
    PERFETTO_DCHECK(!!control_block_);
  }

  AsyncHandleBase(const AsyncHandleBase&) noexcept = default;
  AsyncHandleBase& operator=(const AsyncHandleBase&) noexcept = default;
  AsyncHandleBase(AsyncHandleBase&&) noexcept = default;
  AsyncHandleBase& operator=(AsyncHandleBase&&) noexcept = default;

  std::shared_ptr<AsyncTask_ControlBlock> control_block_;
};

template <typename T/*,
          typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, T>>*/>
class AsyncHandle : public AsyncHandleBase {
 public:
  static AsyncHandle<T> CreateDetached() {
    auto detached_control_block = std::make_shared<AsyncTask_ControlBlock>();
    return AsyncHandle<T>(std::move(detached_control_block));
  }

  explicit AsyncHandle(std::shared_ptr<AsyncTask_ControlBlock> cb)
      : AsyncHandleBase(std::move(cb)) {}

  AsyncHandle(const AsyncHandle&) noexcept = default;
  AsyncHandle& operator=(const AsyncHandle&) noexcept = default;
  AsyncHandle(AsyncHandle&&) noexcept = default;
  AsyncHandle& operator=(AsyncHandle&&) noexcept = default;

  template <typename M>
  void Send(M msg) {
    // Technically we don't need a shared_ptr for `msg_move`, it could be a
    // unique_ptr. But std::function/PostTask doesn't support move-only types.
    control_block_->EnqueueTask(
        [control_block = control_block_,
         msg_move = std::make_shared<M>(std::move(msg))] {
          T* task = static_cast<T*>(control_block->task());
          if (task)
            task->On(std::move(*msg_move));
        });
  }

  // The continuation will be called on the target thread where the AsyncTask
  // lives. This should be used in rare case (e.g. in the main) where the caller
  // is NOT an AsyncTask.
  // TODO figure out a better name.
  // void AwaitFunction(
  //     std::function<void(std::unique_ptr<typename T::Result>)> continuation)
  //     {
  //   control_block_->Await(std::move(continuation));
  // }

  template <
      typename Target,
      typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, Target>>>
  void Await(AsyncHandle<Target> target) {
    // `continuation` will be called on the thread where the current AsyncTask
    // lives (NOT `target`). However the target.Send(), under the hoods, will
    // take care of the PostTask + lifetime checks.
    auto continuation = [target](
                            std::unique_ptr<AsyncMessageBase> result) mutable {
      target.Send(std::move(*static_cast<typename T::Result*>(result.get())));
    };
    control_block_->Await(std::move(continuation));
  }
};

template <typename T>
class AsyncTask : public AsyncTaskBase {
 public:
  AsyncHandle<T> async_handle() { return AsyncHandle<T>(control_block_); }

 protected:
 template<typename Result>
  void Terminate(Result res) {
    static_assert(std::is_same_v<Result, typename T::Result>);
    control_block_->Terminate(std::make_unique<Result>(std::move(res)));
  }
};

template <typename T,
          typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, T>>>
AsyncHandle<T> NewAsyncTask(base::TaskRunner* task_runner) {
  auto detached_control_block = std::make_shared<AsyncTask_ControlBlock>();
  AsyncHandle<T> handle(detached_control_block);

  task_runner->PostTask([task_runner, detached_control_block] {
    detached_control_block->Attach(std::make_unique<T>(), task_runner);
  });
  return handle;
}
////////////////////////////////////////////////////////////////////////////////
// CC file
////////////////////////////////////////////////////////////////////////////////

// void AsyncTaskBase::TerminateInternal(std::unique_ptr<AsyncMessageBase> res) {
//   control_block_->Terminate(std::move(res));
// }

AsyncTaskBase::~AsyncTaskBase() {
  // If this check fails, the AsyncTask has been delete by something else other
  // than a Terminate() call.
  PERFETTO_CHECK(control_block_);
}

AsyncMessageBase::~AsyncMessageBase() = default;

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_ASYNC_H_
