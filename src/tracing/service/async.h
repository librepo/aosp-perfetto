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

#include <memory>
#include <type_traits>
#include <variant>

// TODO fwd declare.
#include "perfetto/base/task_runner.h"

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

  AsyncTaskBase() = default;
  virtual ~AsyncTaskBase() { control_block_->Detach(); }

  // No move or copy.
  AsyncTaskBase(const AsyncTaskBase&) = delete;
  AsyncTaskBase& operator=(const AsyncTaskBase&) = delete;
  AsyncTaskBase(AsyncTaskBase&&) = delete;
  AsyncTaskBase& operator=(AsyncTaskBase&&) = delete;

  void TerminateBase(AsyncMessageBase);

 private:
  bool terminated_ = false;  // No new messages accepted when this == true.
  base::TaskRunner* const task_runner_ = nullptr;
  std::shared_ptr<AsyncTask_ControlBlock> control_block_;
};

// The portiong of an AsyncTask which outlives it.
// It mainly holds the return value, so AsyncHandle(s) can later join on it.
// This class is accessed by different threads and need to be thread safe.
class AsyncTask_ControlBlock {
 public:
  AsyncTask_ControlBlock(base::TaskRunner* task_runner, AsyncTaskBase* task)
      : task_runner_(task_runner), task_(task) {}

  // Can be destroyed on any thread, but we need to ensure that the
  // destruction of the result happens on the same thread of the original
  // AsyncTask.
  // TODO outline and move to .cc
  ~AsyncTask_ControlBlock() {
    AsyncMessageBase* result = result_.release();
    if (!result)
      return;
    task_runner_->PostTask([result] { delete result; });
  }

  void Detach() {
    // TODO thread safety.
    task_ = nullptr;
    // TODO notify handles for join?
  }

  base::TaskRunner* task_runner() const { return task_runner_; }
  AsyncTaskBase* task() const { return task_; }

 private:
  base::TaskRunner* const task_runner_;  // Where the AsyncTask lives.
  AsyncTaskBase* task_;                  // Can be null if dead.
  bool terminated() const { return !!result_; }
  std::unique_ptr<AsyncMessageBase> result_;
};

template <typename Traits>
class AsyncTask : public AsyncTaskBase {
 public:
  void Dispatch(typename Traits::Messages msg) {
    std::visit([this](auto&& x) { On(std::forward(x)); }, std::move(msg));
  }

 protected:
  void Terminate(typename Traits::Result res) {
    TerminateBase(static_cast<AsyncMessageBase>(res));
  }
};

class AsyncHandleBase {
 protected:
  std::shared_ptr<AsyncTask_ControlBlock> control_block_;

  // The thread where this handle lives.
  // TODO not sure if this is necessary.
  base::TaskRunner* handle_task_runner_ = nullptr;
};

template <typename T,
          typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, T>>>
class AsyncHandle : public AsyncHandleBase {
 public:
  void Send(typename T::Messages msg) {
    control_block_->task_runner()->PostTask(
        [control_block = control_block_,
         // Technically we don't need a shared_ptr, could be a unique_ptr, but
         // our PostTask doesn't support move-only types.
         msg_move = std::make_shared<T::Messages>(std::move(msg))] {
          T* task = static_cast<T*>(control_block.get()->task());
          if (task)
            task->Dispatch(std::move(*msg_move));
        });
  }
};

}  // namespace perfetto

#endif  // SRC_TRACING_SERVICE_ASYNC_H_
