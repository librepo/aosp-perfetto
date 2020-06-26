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

#ifndef INCLUDE_PERFETTO_EXT_BASE_THREAD_TASK_RUNNER_H_
#define INCLUDE_PERFETTO_EXT_BASE_THREAD_TASK_RUNNER_H_

#include <functional>
#include <thread>

#include "perfetto/ext/base/unix_task_runner.h"

namespace perfetto {
namespace base {

// // // A UnixTaskRunner backed by a dedicated task thread. Shuts down the runner and
// // // joins the thread upon destruction. Can be moved to transfer ownership.
// // //
// // // Guarantees that:
// // // * the UnixTaskRunner will be constructed and destructed on the task thread.
// // // * the task thread will live for the lifetime of the UnixTaskRunner.
// // //

// // A UnixTaskRunner backed by a dedicated task thread. Shuts down the runner and
// // joins the thread upon destruction. Can be moved to transfer ownership.
// //
// // TODO: comment
// class ThreadTaskRunner : public TaskRunner {
//  public:
//   static ThreadTaskRunner CreateAndStart(const std::string& name = "") {
//     return ThreadTaskRunner(name);
//   }

//   ThreadTaskRunner(const ThreadTaskRunner&) = delete;
//   ThreadTaskRunner& operator=(const ThreadTaskRunner&) = delete;

//   ThreadTaskRunner(ThreadTaskRunner&&) noexcept;
//   ThreadTaskRunner& operator=(ThreadTaskRunner&&);
//   ~ThreadTaskRunner() override;

//   // TODO:  comment
//   void AddDestructionObserver(std::function<void()> ){//callback) {
//     //destruction_observers_.emplace_back(std::move(callback));
//   }

//   // Invokes the given function on the task thread, *blocking* the calling
//   // thread until the function completes. Should be used very sparingly, e.g.
//   // when wiring up a perfetto daemon's threading structure, or in tests. Common
//   // code must not use this, as most code runs on task runners, and therefore
//   // does not own the underlying thread (and thus must not block it).
//   void PostTaskAndBlockUntilCompletion(std::function<void()> fn);

//   // Returns a pointer to the UnixTaskRunner, which is valid for the lifetime of
//   // this ThreadTaskRunner object (unless this object is moved-from, in which
//   // case the pointer remains valid for the lifetime of the new owning
//   // ThreadTaskRunner).
//   //
//   // Warnings:
//   //  * remember that the UnixTaskRunner lives on the task thread, and that not
//   //    all of its methods are thread-safe.
//   //  * do not call Quit() on the returned runner pointer, the termination
//   //    should be handled exclusively by this class' destructor.
//   UnixTaskRunner* unix_runner() const { return task_runner_; }

//   // Can be called from another thread to get the CPU time of the thread the
//   // task runner is executing on.
//   uint64_t GetThreadCPUTimeNsForTesting();

//   // base::TaskRunner impl:
//   void PostTask(std::function<void()> task) override {
//     task_runner_->PostTask(std::move(task));
//   }
//   void PostDelayedTask(std::function<void()> task, uint32_t delay_ms) override {
//     task_runner_->PostDelayedTask(std::move(task), delay_ms);
//   }
//   void AddFileDescriptorWatch(int fd, std::function<void()> task) override {
//     task_runner_->AddFileDescriptorWatch(fd, std::move(task));
//   }
//   void RemoveFileDescriptorWatch(int fd) override {
//     task_runner_->RemoveFileDescriptorWatch(fd);
//   }
//   bool RunsTasksOnCurrentThread() const override {
//     return task_runner_->RunsTasksOnCurrentThread();
//   }

//  private:
//   explicit ThreadTaskRunner(const std::string& name);
//   void RunTaskThread(std::function<void(UnixTaskRunner*)> initializer);

//   UnixTaskRunner* task_runner_ = nullptr;
//   std::thread thread_;
//   // TODO: BUG: currently not enforcing that appends happen on the task thread
//   // also, move-ctor violates threading as well...
  
//   std::vector<std::function<void()>> destruction_observers_;

//   // TODO: remove (can capture in the initial creation)
//   std::string name_;
// };

// TODO:
// * subclass taskrunner? +- virtualness (if people hold ptrs to base in
// uniq_ptr, then need the virtualness)
template <typename T>
class WorkerThread {
 public:
  using InitializerT = std::function<void(base::UnixTaskRunner*, T*)>;
  using FactoryT = std::function<std::unique_ptr<T>(base::UnixTaskRunner*)>;

  explicit WorkerThread(FactoryT factory) {
    std::mutex init_lock;
    std::condition_variable init_cv;

    InitializerT initializer = [this, &init_lock, &init_cv](
        base::UnixTaskRunner* task_runner, T* thread_state) {
      std::lock_guard<std::mutex> lock(init_lock);
      task_runner_ = task_runner;
      state_ = thread_state;
      // Notify while still holding the lock, as init_cv ceases to exist as
      // soon as the main thread observes a non-null task_runner_, and it
      // can wake up spuriously (i.e. before the notify if we had unlocked
      // before notifying).
      init_cv.notify_one();
    };

    thread_ = std::thread(&WorkerThread<T>::RunTaskThread, this,
                          std::move(initializer), std::move(factory));

    std::unique_lock<std::mutex> lock(init_lock);
    init_cv.wait(lock, [this] { return !!task_runner_ && !!state_; });
  }

  // move-only
  WorkerThread(const WorkerThread<T>&) = delete;
  WorkerThread& operator=(const WorkerThread<T>&) = delete;

  WorkerThread(WorkerThread<T>&& other) noexcept
      : thread_(std::move(other.thread_)),
        state_(other.state_),
        task_runner_(other.task_runner_) {
    other.task_runner_ = nullptr;
    other.state_ = nullptr;
  }

  WorkerThread& operator=(WorkerThread<T>&& other) {
    this->~WorkerThread();
    new (this) WorkerThread(std::move(other));
    return *this;
  }

  ~WorkerThread() {
    if (task_runner_) {
      PERFETTO_CHECK(!task_runner_->QuitCalled());
      task_runner_->Quit();

      PERFETTO_DCHECK(thread_.joinable());
    }
    if (thread_.joinable())
      thread_.join();
  }

  T* operator->() { return state_; }
  UnixTaskRunner* runner() { return task_runner_; }
  UnixTaskRunner* runner() const { return task_runner_; }

 private:
  void RunTaskThread(InitializerT initializer, FactoryT factory) {
    // TODO: thread names

    UnixTaskRunner task_runner;
    std::unique_ptr<T> owned_state = factory(&task_runner);
    task_runner.PostTask(
        std::bind(std::move(initializer), &task_runner, owned_state.get()));
    task_runner.Run();
    // Control flow continues once the task_runner has quit (due to the
    // WorkerThread's destructor). Which will now destroy the owned_state and
    // the unix task runner.
    // task_runner might hold onto tasks that were enqueued but not run, which
    // will also be destroyed here.
  }

  std::thread thread_;
  // Valid for the lifetime of |WorkerThread|. This pointer is non-owning, but
  // the class itself does own the pointee (on the stack of the task thread).
  T* state_ = nullptr;
  UnixTaskRunner* task_runner_ = nullptr;
};

class ThreadTaskRunner : public TaskRunner {
 public:
  struct Empty {};
  static ThreadTaskRunner CreateAndStart(const std::string& = "") { // TODO: name
    auto factory = [](TaskRunner*) {
      return std::unique_ptr<Empty>{new Empty()}; // TODO: ewww (non-nullptr under this design)
    };
    return ThreadTaskRunner(std::move(factory));
  }

  // move-only
  ThreadTaskRunner(const ThreadTaskRunner&) = delete;
  ThreadTaskRunner& operator=(const ThreadTaskRunner&) = delete;

  ThreadTaskRunner(ThreadTaskRunner&& other) noexcept
      : worker_thread_(std::move(other.worker_thread_)) {}

  ThreadTaskRunner& operator=(ThreadTaskRunner&& other) {
    this->~ThreadTaskRunner();
    new (this) ThreadTaskRunner(std::move(other));
    return *this;
  }

  ~ThreadTaskRunner() override = default;

  // base::TaskRunner impl:
  void PostTask(std::function<void()> task) override;
  void PostDelayedTask(std::function<void()> task, uint32_t delay_ms) override;
  void AddFileDescriptorWatch(int fd, std::function<void()> task) override;
  void RemoveFileDescriptorWatch(int fd) override;
  bool RunsTasksOnCurrentThread() const override;

//   // Invokes the given function on the task thread, *blocking* the calling
//   // thread until the function completes. Should be used very sparingly, e.g.
//   // when wiring up a perfetto daemon's threading structure, or in tests. Common
//   // code must not use this, as most code runs on task runners, and therefore
//   // does not own the underlying thread (and thus must not block it).
   void PostTaskAndBlockUntilCompletion(std::function<void()> fn);

//   // Returns a pointer to the UnixTaskRunner, which is valid for the lifetime of
//   // this ThreadTaskRunner object (unless this object is moved-from, in which
//   // case the pointer remains valid for the lifetime of the new owning
//   // ThreadTaskRunner).
//   //
//   // Warnings:
//   //  * remember that the UnixTaskRunner lives on the task thread, and that not
//   //    all of its methods are thread-safe.
//   //  * do not call Quit() on the returned runner pointer, the termination
//   //    should be handled exclusively by this class' destructor.
 UnixTaskRunner* unix_runner() const { return worker_thread_.runner(); } // TODO: temp compat

//   // Can be called from another thread to get the CPU time of the thread the
//   // task runner is executing on.
   uint64_t GetThreadCPUTimeNsForTesting();

 private:
  explicit ThreadTaskRunner(
      std::function<std::unique_ptr<Empty>(TaskRunner*)> factory);

  WorkerThread<Empty> worker_thread_;
};

// // TODO: comment
// // ThreadTaskRunnerWithState
// //
// // Mention that this is doing an extra blocking call for no reason, it'd be
// // marginally better to instead build the TTR on top of TTRWithState (this class
// // is doing the opposite), as it'd require only one blocking init task. Primiano
// // was against it though.
// template <typename T>
// class WorkerThread {
//  public:
//   // Mandate the use of a default deleter, as the function must act as a simple
//   // factory. If changing this, update the destruction observer task appropriately.
//   using FactoryT = std::function<std::unique_ptr<T, std::default_delete<T>>(
//       base::TaskRunner*)>;

//   // TODO: move into .cc?
//   WorkerThread(FactoryT factory, const std::string& thread_name = "")
//       : thread_task_runner_(ThreadTaskRunner::CreateAndStart(thread_name)) {
//     auto init_task = [this, factory]() {
//       // Construct the object on the task thread, and ensure that it is
//       // destructed on that thread.
//       std::unique_ptr<T> new_state = factory(thread_task_runner_.unix_runner());
//       T* raw_ptr = new_state.release();
//       thread_task_runner_.AddDestructionObserver([raw_ptr] { delete raw_ptr; });

//       // Also remember a pointer to the state ourselves.
//       state_ = raw_ptr;
//     };
//     thread_task_runner_.PostTaskAndBlockUntilCompletion(init_task);
//   }

//   // move-only
//   WorkerThread(const WorkerThread<T>&) = delete;
//   WorkerThread& operator=(const WorkerThread<T>&) = delete;
//   WorkerThread(WorkerThread<T>&&) noexcept = default;
//   WorkerThread& operator=(WorkerThread<T>&&) = default;
//   ~WorkerThread() = default;

//   T* operator->() { return state_; }
//   ThreadTaskRunner* thread_task_runner() { return &thread_task_runner_; }

//  private:
//   // TODO: document validity timeframe
//   T* state_ = nullptr;
//   ThreadTaskRunner thread_task_runner_;
// };



}  // namespace base
}  // namespace perfetto

#endif  // INCLUDE_PERFETTO_EXT_BASE_THREAD_TASK_RUNNER_H_
