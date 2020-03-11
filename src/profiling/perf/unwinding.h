/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef SRC_PROFILING_PERF_UNWINDING_H_
#define SRC_PROFILING_PERF_UNWINDING_H_

#include <map>
#include <thread>

#include <linux/perf_event.h>
#include <stdint.h>

#include <unwindstack/Error.h>

#include "perfetto/base/flat_set.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/unix_task_runner.h"
#include "perfetto/ext/tracing/core/basic_types.h"
#include "src/profiling/common/unwind_support.h"
#include "src/profiling/perf/common_types.h"
#include "src/profiling/perf/unwind_queue.h"

namespace {
constexpr static uint32_t kUnwindQueueCapacity = 2048;
}

namespace perfetto {
namespace profiling {

// Unwinds callstacks based on the sampled stack and register state (see
// |ParsedSample|). Has a single unwinding ring queue, shared across
// all data sources.
//
// Samples cannot be unwound without having /proc/<pid>/{maps,mem} file
// descriptors for that process. This lookup can be asynchronous (e.g. on
// Android), so the unwinder might have to wait before it can process (or
// discard) some of the enqueued samples. To avoid blocking the entire queue,
// the unwinder is allowed to process the entries out of order.
//
// Besides the queue, all interactions between the unwinder and the rest of the
// producer logic are through posted tasks.
//
// As unwinding times are long-tailed (example measurements: median <1ms,
// worst-case ~1000ms), the unwinder runs on a dedicated thread to avoid
// starving the rest of the producer's work (including IPC and consumption of
// records from the kernel ring buffers).
//
// This class should not be instantiated directly, use the |UnwinderHandle|
// below instead.
//
// TODO(rsavitski): while the inputs to the unwinder are batched as a result of
// the reader posting a wakeup only after consuming a batch of kernel samples,
// the Unwinder might be staggering wakeups for the producer thread by posting a
// task every time a sample has been unwound. Evaluate how bad these wakeups are
// in practice, and consider also implementing a batching strategy for the
// unwinder->serialization handoff (which isn't very latency-sensitive).
class Unwinder {
 public:
  // Callbacks from the unwinder to the primary producer thread.
  class Delegate {
   public:
    virtual void PostEmitSample(DataSourceInstanceID ds_id,
                                CompletedSample sample) = 0;
    virtual void PostEmitUnwinderSkippedSample(DataSourceInstanceID ds_id,
                                               ParsedSample sample) = 0;
    virtual void PostFinishDataSourceStop(DataSourceInstanceID ds_id) = 0;

    virtual ~Delegate();
  };

  // For construction on ThreadTaskRunner2.
  // TODO: reference return type as ThreadTaskRunner2<Unwinder>::FactoryT?
  static std::function<std::unique_ptr<Unwinder>(base::UnixTaskRunner*)>
  GetFactory(Delegate* delegate) {
    // runs on the task thread:
    return [delegate](base::UnixTaskRunner* task_runner) {
      return std::unique_ptr<Unwinder>(new Unwinder(delegate, task_runner));
    };
  }

  ~Unwinder() { PERFETTO_DCHECK_THREAD(thread_checker_); }

  // public post API:
  void PostStartDataSource(DataSourceInstanceID ds_id);
  void PostAdoptProcDescriptors(DataSourceInstanceID ds_id,
                                pid_t pid,
                                base::ScopedFile maps_fd,
                                base::ScopedFile mem_fd);
  void PostRecordTimedOutProcDescriptors(DataSourceInstanceID ds_id, pid_t pid);
  void PostProcessQueue();
  void PostInitiateDataSourceStop(DataSourceInstanceID ds_id);

  // public getter to a threadsafe structure:
  UnwindQueue<UnwindEntry, kUnwindQueueCapacity>& unwind_queue() {
    return unwind_queue_;
  }

 private:
  struct ProcessState {
    enum class Status {
      kResolving,  // unwinder waiting on proc-fds for the process
      kResolved,   // proc-fds available, can unwind samples
      kExpired     // proc-fd lookup timed out, will discard samples
    };

    Status status = Status::kResolving;
    // Present iff status == kResolved.
    base::Optional<UnwindingMetadata> unwind_state;
    // Used to distinguish first-time unwinding attempts for a process, for
    // logging purposes.
    bool attempted_unwinding = false;
  };

  struct DataSourceState {
    enum class Status { kActive, kShuttingDown };

    Status status = Status::kActive;
    std::map<pid_t, ProcessState> process_states;
  };

  Unwinder(Delegate* delegate, base::UnixTaskRunner* task_runner);

  // Marks the data source as valid and active at the unwinding stage.
  void StartDataSource(DataSourceInstanceID ds_id);

  void AdoptProcDescriptors(DataSourceInstanceID ds_id,
                            pid_t pid,
                            base::ScopedFile maps_fd,
                            base::ScopedFile mem_fd);
  void RecordTimedOutProcDescriptors(DataSourceInstanceID ds_id, pid_t pid);

  // Primary task. Processes the enqueued samples using
  // |ConsumeAndUnwindReadySamples|, and re-evaluates data source state.
  void ProcessQueue();

  // Processes the enqueued samples for which all unwinding inputs are ready.
  // Returns the set of data source instances which still have samples pending
  // (i.e. waiting on the proc-fds).
  base::FlatSet<DataSourceInstanceID> ConsumeAndUnwindReadySamples();

  CompletedSample UnwindSample(const ParsedSample& sample,
                               UnwindingMetadata* unwind_state,
                               bool pid_unwound_before);

  // Marks the data source as shutting down at the unwinding stage. It is known
  // that no new samples for this source will be pushed into the queue, but we
  // need to delay the unwinder state teardown until all previously-enqueued
  // samples for this source are processed.
  void InitiateDataSourceStop(DataSourceInstanceID ds_id);

  // Tears down unwinding state for the data source without any outstanding
  // samples, and informs the service that it can continue the shutdown
  // sequence.
  void FinishDataSourceStop(DataSourceInstanceID ds_id);

  void ResetAndEnableUnwindstackCache();

  base::UnixTaskRunner* const task_runner_;
  Delegate* const delegate_;
  UnwindQueue<UnwindEntry, kUnwindQueueCapacity> unwind_queue_;
  std::map<DataSourceInstanceID, DataSourceState> data_sources_;

  PERFETTO_THREAD_CHECKER(thread_checker_)
};

// Resource handle to a thread with a bound task runner and an instance of T.
template <typename T>
class ThreadTaskRunner2 {
 public:
  using InitializerT = std::function<void(base::UnixTaskRunner*, T*)>;
  using FactoryT = std::function<std::unique_ptr<T>(base::UnixTaskRunner*)>;

  ThreadTaskRunner2(FactoryT factory) {
    std::mutex init_lock;
    std::condition_variable init_cv;

    InitializerT initializer = [this, &init_lock, &init_cv](
                                   base::UnixTaskRunner* task_runner,
                                   T* owned_state) {
      std::lock_guard<std::mutex> lock(init_lock);
      task_runner_ = task_runner;
      owned_state_ = owned_state;
      // Notify while still holding the lock, as init_cv ceases to exist as
      // soon as the main thread observes a non-null task_runner_, and it
      // can wake up spuriously (i.e. before the notify if we had unlocked
      // before notifying).
      init_cv.notify_one();
    };

    thread_ = std::thread(&ThreadTaskRunner2::RunTaskThread, this,
                          std::move(initializer), std::move(factory));
    //                    ^ TODO: these moves are NOP on c++11 afaiu

    std::unique_lock<std::mutex> lock(init_lock);
    init_cv.wait(lock, [this] { return !!task_runner_ && !!owned_state_; });
  }

  ~ThreadTaskRunner2() {
    if (task_runner_) {
      PERFETTO_CHECK(!task_runner_->QuitCalled());
      task_runner_->Quit();

      PERFETTO_DCHECK(thread_.joinable());
    }
    if (thread_.joinable())
      thread_.join();
  }

  T* operator->() { return owned_state_; }

 private:
  void RunTaskThread(InitializerT initializer, FactoryT factory) {
    base::UnixTaskRunner task_runner;
    std::unique_ptr<T> owned_state = factory(&task_runner);
    task_runner.PostTask(
        std::bind(std::move(initializer), &task_runner, owned_state.get()));
    task_runner.Run();

    // Control flow continues once the task_runner has quit (due to the TTR's
    // destructor). Which will now destroy the owned_state and the unix task
    // runner.
    // task_runner might hold onto tasks that were enqueued but not run, which
    // will also be destroyed here.
  }

  std::thread thread_;
  base::UnixTaskRunner* task_runner_ = nullptr;
  T* owned_state_ = nullptr;
};

}  // namespace profiling
}  // namespace perfetto

#endif  // SRC_PROFILING_PERF_UNWINDING_H_
