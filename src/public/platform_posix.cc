/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "perfetto/base/thread_task_runner.h"
#include "perfetto/public/internal/tracing_tls.h"
#include "perfetto/public/platform.h"
#include "perfetto/public/trace_writer_base.h"

namespace perfetto {

namespace {

class PlatformPosix : public Platform {
 public:
  ~PlatformPosix() override;

  ThreadLocalObject* GetOrCreateTheadLocalObject() override;
  std::unique_ptr<base::TaskRunner> CreateTaskRunner(
      CreateTaskRunnerArgs) override;
};

class TaskRunnerInstance : public base::TaskRunner {
 public:
  TaskRunnerInstance();
  ~TaskRunnerInstance() override;

  void PostTask(std::function<void()>) override;
  void PostDelayedTask(std::function<void()>, uint32_t delay_ms) override;
  void AddFileDescriptorWatch(int fd, std::function<void()>) override;
  void RemoveFileDescriptorWatch(int fd) override;
  bool RunsTasksOnCurrentThread() const override;

 private:
  base::ThreadTaskRunner thread_task_runner_;
};

PlatformPosix::~PlatformPosix() = default;

Platform::ThreadLocalObject* PlatformPosix::GetOrCreateTheadLocalObject() {
// In Chrome this should be implemented using Chrome's base::ThreadLocalStorage.
// TODO: not sure about v8 and other embedders, can we rely on c++11
// thread_local with non-POD objects. How is it implemented on Windows?
// The alternative is to rely on at-exit dtors? We need some sort of
// garbage-collection when we try to create new ones.

// TODO: what happens if the service is destroyed before the thread-local
// TraceWriter(s). If that happens they'll try to commit on a freed object.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wexit-time-destructors"
  thread_local std::unique_ptr<ThreadLocalObject> tls(
      Platform::ThreadLocalObject::CreateInstance());
#pragma GCC diagnostic pop
  return tls.get();
}

std::unique_ptr<base::TaskRunner> PlatformPosix::CreateTaskRunner(
    CreateTaskRunnerArgs) {
  return std::unique_ptr<base::TaskRunner>(new TaskRunnerInstance());
}

TaskRunnerInstance::TaskRunnerInstance()
    : thread_task_runner_(base::ThreadTaskRunner::CreateAndStart()) {}
TaskRunnerInstance::~TaskRunnerInstance() = default;
void TaskRunnerInstance::PostTask(std::function<void()> func) {
  thread_task_runner_.get()->PostTask(func);
}

void TaskRunnerInstance::PostDelayedTask(std::function<void()> func,
                                         uint32_t delay_ms) {
  thread_task_runner_.get()->PostDelayedTask(func, delay_ms);
}

void TaskRunnerInstance::AddFileDescriptorWatch(int fd,
                                                std::function<void()> func) {
  thread_task_runner_.get()->AddFileDescriptorWatch(fd, func);
}

void TaskRunnerInstance::RemoveFileDescriptorWatch(int fd) {
  thread_task_runner_.get()->RemoveFileDescriptorWatch(fd);
}

bool TaskRunnerInstance::RunsTasksOnCurrentThread() const {
  return thread_task_runner_.get()->RunsTasksOnCurrentThread();
}

}  // namespace

// static
Platform* Platform::GetDefaultPlatform() {
  static PlatformPosix* instance = new PlatformPosix();
  return instance;
}

}  // namespace perfetto
