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

#include "perfetto/ext/base/threading/thread_pool.h"

namespace perfetto {
namespace base {

ThreadPool::ThreadPool(uint32_t thread_count) {
  for (uint32_t i = 0; i < thread_count; ++i) {
    threads_.emplace_back(ThreadTaskRunner::CreateAndStart());
    available_threads_.emplace_back(i);
  }
}

void ThreadPool::PostTask(std::function<void()> fn) {
  std::lock_guard<std::mutex> guard(mutex_);
  pending_tasks_.emplace_back(std::move(fn));
  if (available_threads_.empty()) {
    return;
  }
  uint32_t i = available_threads_.back();
  available_threads_.pop_back();
  threads_[i].PostTask([this, i]() { RunPendingTasksOnPooledThread(i); });
}

void ThreadPool::RunPendingTasksOnPooledThread(uint32_t i) {
  for (;;) {
    std::function<void()> fn;
    {
      std::lock_guard<std::mutex> guard_inner(mutex_);
      if (pending_tasks_.empty()) {
        available_threads_.emplace_back(i);
        return;
      }
      fn = std::move(pending_tasks_.front());
      pending_tasks_.pop_front();
    }
    fn();
  }
}

}  // namespace base
}  // namespace perfetto
