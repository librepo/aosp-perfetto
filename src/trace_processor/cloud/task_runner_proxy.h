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

#ifndef SRC_TRACE_PROCESSOR_CLOUD_TASK_RUNNER_PROXY_H_
#define SRC_TRACE_PROCESSOR_CLOUD_TASK_RUNNER_PROXY_H_

#include <functional>
#include <memory>
#include <mutex>
#include <utility>

#include "perfetto/base/task_runner.h"
#include "perfetto/ext/base/thread_safe_weak_ptr.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/ext/trace_processor/cloud/environment.h"
#include "perfetto/ext/trace_processor/cloud/manager.h"
#include "perfetto/ext/trace_processor/cloud/session.h"
#include "perfetto/ext/trace_processor/cloud/session_shard.h"
#include "perfetto/ext/trace_processor/cloud/worker.h"
#include "src/trace_processor/cloud/trace_processor_handle.h"

namespace perfetto {
namespace trace_processor {
namespace cloud {

// Proxy for moving destruction of a Session to a task runner.
//
// The motivation is that we need the destruction of the real implementation to
// happen on the task runner thread but we have no control over where the caller
// decides to destroy the Session.
//
// These proxies post the destruction of the Session to the task runner thread.
// This allows the proxy to be destroyed on any thread but the underlying
// Session to be correctly destroyed on the task runner thread.
class TaskRunnerSessionProxy : public Session {
 public:
  explicit TaskRunnerSessionProxy(
      base::TaskRunner*,
      Session*,
      std::function<void()>,
      base::ThreadSafeWeakPtrFactory<Session::Callback>);
  ~TaskRunnerSessionProxy() override;

  void ProcessRequest(const Request& proto) override;

 private:
  base::TaskRunner* task_runner_ = nullptr;
  Session* session_ = nullptr;
  std::function<void()> destructor_fn_;

  // Keep last.
  base::ThreadSafeWeakPtrFactory<Session::Callback> weak_ptr_factory_;
};

// Proxy for moving destruction of a SessionShard to a task runner.
//
// See |TaskRunnerSessionProxy| for motivation on this class.
class TaskRunnerSessionShardProxy : public SessionShard {
 public:
  explicit TaskRunnerSessionShardProxy(
      base::TaskRunner*,
      SessionShard*,
      std::function<void()>,
      base::ThreadSafeWeakPtrFactory<SessionShard::Callback>);
  ~TaskRunnerSessionShardProxy() override;

  void ProcessRequest(const Request&) override;

 private:
  base::TaskRunner* task_runner_ = nullptr;
  SessionShard* shard_ = nullptr;
  std::function<void()> destructor_fn_;

  // Keep last.
  base::ThreadSafeWeakPtrFactory<SessionShard::Callback> weak_ptr_factory_;
};

// Utility class which exposes functionality for executing callbacks on a task
// runner. This reduces the "ceremony" around handling of PostTask/WeakPtr
// checks.
template <typename T>
class TaskRunnerExecutor {
 public:
  explicit TaskRunnerExecutor(base::TaskRunner* task_runner)
      : task_runner_(task_runner) {}

  template <typename Fn>
  void ExecuteOnTaskRunnerIfAlive(Fn&& fn) {
    base::WeakPtr<T> weak_callback = weak_callback_;
    task_runner_->PostTask([weak_callback, fn]() {
      if (!weak_callback) {
        return;
      }
      fn();
    });
  }

  void BindWeakCallback(base::WeakPtr<T> weak_callback) {
    weak_callback_ = weak_callback;
  }

 private:
  base::TaskRunner* task_runner_ = nullptr;
  base::WeakPtr<T> weak_callback_;
};

// Helper function which executes |fn| on the task runner and blocks waiting for
// the result.
template <typename Fn>
auto ExecuteAndGetOnTaskRunner(base::TaskRunner* task_runner, Fn&& fn)
    -> decltype(fn()) {
  using T = decltype(fn());
  std::condition_variable cv;
  std::mutex mutex;
  T obj{};
  bool done = false;
  task_runner->PostTask([&mutex, &cv, &obj, &fn, &done] {
    std::unique_lock<std::mutex> guard(mutex);
    obj = fn();
    done = true;
    cv.notify_one();
  });
  std::unique_lock<std::mutex> guard_outer(mutex);
  cv.wait(guard_outer, [&done]() { return done; });
  return obj;
}

}  // namespace cloud
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_CLOUD_TASK_RUNNER_PROXY_H_
