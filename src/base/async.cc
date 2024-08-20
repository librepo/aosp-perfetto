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

#include <algorithm>

namespace perfetto::base {

AsyncTask_ControlBlock::AsyncTask_ControlBlock() = default;

AsyncTask_ControlBlock::~AsyncTask_ControlBlock() {
#if PERFETTO_DCHECK_IS_ON()
  std::lock_guard<std::mutex> lock_(mutex_);
  PERFETTO_DCHECK(state_ == kDetached || state_ == kTerminated);
  PERFETTO_DCHECK(!instance_);
#endif
}

void AsyncTask_ControlBlock::Attach(
    TaskRunner* task_runner,
    AsyncTaskBase* task,
    std::unique_ptr<AsyncTaskBase> instance_owned) {
  std::unique_lock<std::mutex> lock(mutex_);
  PERFETTO_DCHECK(task && task_runner);
  PERFETTO_DCHECK(!instance_ && !task_runner_);
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
  PERFETTO_DCHECK(!instance_owned || instance_owned.get() == task);

  task_runner_ = task_runner;
  instance_owned_ = std::move(instance_owned);
  instance_ = task;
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
      int64_t ms = std::max(t.deadline_ms - now_ms, int64_t(0));
      tr->PostDelayedTask(std::move(t.task), static_cast<uint32_t>(ms));
    }
  }  // for (QueuedTask : task_queue_detached)
}

void AsyncTask_ControlBlock::Terminate() {
  PERFETTO_DCHECK(task_runner_->RunsTasksOnCurrentThread());
  if (state_ == kTerminated)
    return;  // Can happen when using SendWithReply()
  std::unique_lock<std::mutex> lock(mutex_);
  state_ = kTerminated;
  instance_ = nullptr;
  AsyncTaskBase* instance_owned = instance_owned_.release();
  if (instance_owned) {
    task_runner_->PostTask([instance_owned] {
      // The dtor of AsyncTask will deref the control block. If there are no
      // outstanding AsyncHandle<> around, that will in turn cause the
      // destruction of the control block. Otherwise it will be destroyed when
      // the last AsyncHandle goes away.
      delete instance_owned;
    });
    // In the case of non-owned task, ControlBlock will be dereferenced (and
    // destroyed if there are no other pending handles) when the owner of the
    // task destroys the AsyncTask.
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

AsyncTaskBase::AsyncTaskBase() = default;

AsyncTaskBase::~AsyncTaskBase() {
  // ControlBlock must be destroyed always after the AsyncTask. If this check
  // fails, something is going wrong (e.g., the AsyncTask has been deleted by
  // something else other than a Terminate() call)
  PERFETTO_DCHECK(control_block_);

  // If the AsyncTask is non-owned (i.e. as been created with AttachInstance()
  // and something else owns its lifetime) it is possible that it gets destroyed
  // without a call to Terminate(). In this case trigger a Terminate() call, so
  // the control block gets detached. Note that the ControlBlock can keep living
  // for longer as its lifetime depends on the presence of other AsyncHandle(s).
  if (control_block_->is_attached()) {
    PERFETTO_DCHECK(!control_block_->owns_lifecycle_of_task());
    control_block_->Terminate();
  }
}

void AsyncTaskBase::SelfPostTask(std::function<void()> task) {
  control_block_->task_runner()->PostTask(
      [cb = control_block_, task = std::move(task)] {
        if (cb->is_attached())
          task();
      });
}

TaskRunner* AsyncTaskBase::task_runner() const {
  return control_block_->task_runner();
}

}  // namespace perfetto::base
