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

#include "perfetto/ext/base/async.h"

namespace perfetto::base {

AsyncTask_ControlBlock::~AsyncTask_ControlBlock() {
  result_.reset();
#if PERFETTO_DCHECK_IS_ON()
  std::lock_guard<std::mutex> lock_(mutex_);
  PERFETTO_DCHECK(state_ == kDetached || state_ == kTerminated);
  PERFETTO_DCHECK(!task_);
#endif
}

void AsyncTask_ControlBlock::Attach(TaskRunner* task_runner,
                                    AsyncTaskBase* task,
                                    std::unique_ptr<AsyncTaskBase> task_owned) {
  std::unique_lock<std::mutex> lock(mutex_);
  PERFETTO_DCHECK(task && task_runner);
  PERFETTO_DCHECK(!task_ && !task_runner_);
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
  PERFETTO_DCHECK(!task_owned || task_owned.get() == task);

  // At this point attrs_ must be set either by the CB ctor or by SetAttrs().
  PERFETTO_DCHECK(attrs_);

  task_runner_ = task_runner;
  task_owned_ = std::move(task_owned);
  task_ = task;
  state_ = kAttached;

  // If messages were queued up before the Attach call, deliver them now.
  auto task_queue_detached = std::move(task_queue_detached_);
  TaskRunner* tr = task_runner_;
  lock.unlock();

  const int64_t now_ms = base::GetWallTimeMs().count();
  for (QueuedTask& t : task_queue_detached) {
    if (t.deadline_ms == 0) {
      tr->PostTask(std::move(t.task));
    } else {
      int64_t ms = std::max(t.deadline_ms - now_ms, 0LL);
      tr->PostDelayedTask(std::move(t.task), static_cast<uint32_t>(ms));
    }
  }  // for (QueuedTask : task_queue_detached)
}

// Can be called from any thread.
void AsyncTask_ControlBlock::RegisterContinuation(
    std::function<void(AsyncMessageBase*)> continuation) {
  std::unique_lock<std::mutex> lock(mutex_);
  // We can register at most one continuation. Doing otherwise requires the
  // result to be a copy-able type, which is inconvenient for the caller.
  PERFETTO_DCHECK(continuation_ == nullptr);
  continuation_ = std::move(continuation);
  MaybeDispatchResult(std::move(lock));
}

void AsyncTask_ControlBlock::Terminate(
    std::shared_ptr<AsyncMessageBase> result) {
  PERFETTO_DCHECK(task_runner_->RunsTasksOnCurrentThread());
  // Note: `result` can be nullptr in the case of a termination-on-dtor when
  // the AsyncTask lifecycle is owned externally.
  PERFETTO_DCHECK(!result_);
  if (state_ == kTerminated)
    return;  // Can happen when using SendWithReply()
  std::unique_lock<std::mutex> lock(mutex_);
  result_ = std::move(result);
  state_ = kTerminated;
  task_ = nullptr;
  AsyncTaskBase* task_owned = task_owned_.release();
  if (task_owned) {
    task_runner_->PostTask([task_owned] {
      // The dtor of AsyncTask will deref the control block. If there are no
      // outstanding AsyncHandle<> around, that will in turn cause the
      // destruction of the control block. Otherwise it will be destroyed when
      // the last AsyncHandle goes away.
      delete task_owned;
    });
    // In the case of non-owned task, ControlBlock will be dereferenced (and
    // destroyed if there are no other pending handles) when the owner of the
    // task destroys the AsyncTask.
  }
  auto termination_tasks = std::move(termination_tasks_);
  MaybeDispatchResult(std::move(lock));

  // Note: the lock is released at this point after passing it to MabeDispatch.

  while (!termination_tasks.empty()) {
    TerminationTask& tt = termination_tasks.front();
    tt.task_runner->PostTask(std::move(tt.task));
    termination_tasks.pop_front();
  }
}

// `f` is guaranteed to run only when the ControlBlock is attached to a
// valid AsyncTask. However, the passed `f` needs to check that the task has
// not terminated in the meanwhile.
// Can be called from any thread.
void AsyncTask_ControlBlock::EnqueueTask(std::function<void()> f,
                                         uint32_t delay_ms) {
  std::unique_lock<std::mutex> lock_(mutex_);
  base::TaskRunner* tr = task_runner_;
  switch (state_) {
    case kDetached:
      task_queue_detached_.emplace_back(QueuedTask{
          std::move(f), delay_ms == 0 ? 0LL
                                      : base::GetWallTimeMs().count() +
                                            static_cast<int64_t>(delay_ms)});
      break;
    case kAttached:
      lock_.unlock();
      if (delay_ms == 0) {
        tr->PostTask(std::move(f));
      } else {
        tr->PostDelayedTask(std::move(f), delay_ms);
      }
      break;
    case kTerminated:
      // Drop the message silently if terminated.
      break;
  }
}

void AsyncTask_ControlBlock::EnqueueTerminationTask(TerminationTask tt) {
  std::lock_guard<std::mutex> lock_(mutex_);
  switch (state_) {
    case kDetached:
    case kAttached:
      termination_tasks_.emplace_back(std::move(tt));
      break;
    case kTerminated:
      // Run directly if terminated.
      tt.task_runner->PostTask(std::move(tt.task));
      break;
  }
}

// The caller must hold `mutex_'.
// Can be called from any thread:
// - From our `task_runner_` when this is invoked by Terminate() and a
//   continuation was previously registered.
// - From a random thread that calls Then() after the task is terminated.
void AsyncTask_ControlBlock::MaybeDispatchResult(std::unique_lock<std::mutex>) {
  if (!result_ || !continuation_)
    return;
  task_runner_->PostTask(
      [continuation = std::move(continuation_), result = std::move(result_)] {
        continuation(result.get());
      });
  continuation_ = nullptr;
}

AsyncTaskBase::AsyncTaskBase() = default;

AsyncTaskBase::~AsyncTaskBase() {
  // ControlBlock must be destroyed always after the AsyncTask. If this check
  // fails, something is going wrong (e.g., the AsyncTask has been deleted by
  // something else other than a Terminate() call)
  PERFETTO_DCHECK(control_block_);

  // If the AsyncTask is non-owned (some code outside owns its lifetime) it is
  // possible that it gets destroyed without a call to Terminate(). In this case
  // trigger a Terminate() call, so the control block gets detached. Note that
  // the ControlBlock can keep living for longer as its lifetime depends on
  // the presence of other AsyncHandle(s).
  if (control_block_->is_attached()) {
    PERFETTO_DCHECK(!control_block_->owns_lifecycle_of_task());
    control_block_->Terminate(nullptr);
  }
}

void AsyncTaskBase::PostDelayedTask(std::function<void()> task,
                                    uint32_t timeout_ms) {
  control_block_->task_runner()->PostDelayedTask(
      [cb = control_block_, task = std::move(task)] {
        if (cb->is_attached())
          task();
      },
      timeout_ms);
}

TaskRunner* AsyncTaskBase::task_runner() const {
  return control_block_->task_runner();
}

AsyncMessageBase::~AsyncMessageBase() = default;
AsyncTaskReadonlyAttrs::~AsyncTaskReadonlyAttrs() = default;

}  // namespace perfetto::base
