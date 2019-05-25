/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include "perfetto/base/metatrace.h"

#include "perfetto/base/task_runner.h"

namespace perfetto {
namespace metatrace {

std::atomic<bool> g_enabled{0};

// static members
constexpr size_t RingBuffer::kCapacity;
std::array<Record, RingBuffer::kCapacity> RingBuffer::records_;
std::atomic<bool> RingBuffer::read_task_queued_;
std::atomic<uint64_t> RingBuffer::wr_index_;
std::atomic<uint64_t> RingBuffer::rd_index_;
std::atomic<bool> RingBuffer::has_overruns_;

namespace {

// std::function<> is not trivially de/constructible. Wrapping it in a
// heap-allocated struct to avoid static initializers.
struct Delegate {
  static Delegate* GetInstance() {
    static Delegate* instance = new Delegate();
    return instance;
  }

  base::TaskRunner* task_runner = nullptr;
  std::function<void()> read_task;
};

}  // namespace

void Enable(std::function<void()> read_task, base::TaskRunner* task_runner) {
  PERFETTO_DCHECK(read_task);
  PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
  Delegate* dg = Delegate::GetInstance();

  // Re-initialization is fine, but it must happen on the same task runner.
  PERFETTO_CHECK(!dg->task_runner || task_runner == dg->task_runner);
  dg->task_runner = task_runner;
  dg->read_task = std::move(read_task);
  RingBuffer::Reset();
  g_enabled.store(true, std::memory_order_release);
}

void Disable() {
  g_enabled.store(false, std::memory_order_release);
  Delegate* dg = Delegate::GetInstance();
  PERFETTO_DCHECK(!dg->task_runner ||
                  dg->task_runner->RunsTasksOnCurrentThread());
  dg->task_runner = nullptr;
  dg->read_task = nullptr;
}

// static
void RingBuffer::Reset() {
  memset(&records_[0], 0, sizeof(records_));
  wr_index_ = 0;
  rd_index_ = 0;
  has_overruns_ = 0;
  read_task_queued_ = false;
}

// static
void RingBuffer::EnqueueReadTask() {
  RingBuffer::read_task_queued_ = true;
  Delegate* dg = Delegate::GetInstance();
  if (!dg->task_runner)
    return;
  dg->task_runner->PostTask([] {
    // Might have been disabled in the meantime.
    if (Delegate::GetInstance()->read_task)
      Delegate::GetInstance()->read_task();
    RingBuffer::read_task_queued_ = false;
  });
}

// static
bool RingBuffer::IsOnValidTaskRunner() {
  auto* task_runner = Delegate::GetInstance()->task_runner;
  return !task_runner || task_runner->RunsTasksOnCurrentThread();
}

}  // namespace metatrace
}  // namespace perfetto
