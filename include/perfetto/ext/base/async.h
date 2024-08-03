/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_BASE_ASYNC_H_
#define INCLUDE_PERFETTO_EXT_BASE_ASYNC_H_

#include <stddef.h>

#include <initializer_list>
#include <list>
#include <memory>
#include <mutex>
#include <type_traits>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/base/time.h"

// A set of utilities for message-passing automata for concurrency without
// shared state multi-threading.
//                                          +-------------------+
//                                        +-| AsyncHandle<Task> |
//           +--- unique_ptr -+           | +-------------------+
//           V                |           |
//   +-----------+     +--------------+   | +-------------------+
//   | AsyncTask | <-- | ControlBlock | <-+-| AsyncHandle<Task> |
//   +-----------+     +--------------+   | +-------------------+
//           |               ^    ^       |
//           +-- shared_ptr -+    |       | +-------------------+
//                                |       +-| AsyncHandle<Task> |
//                                |         +-------------------+
//                                |                 |
//                                +---- shared_ptr -+
//
// Key concepts:
//
// AsyncTask:
//  - Owns the business logic of the state machine. It must be subclassed to be
//    used.
//  - Is created, lives and is destroyed on a single thread. The thread is
//    chosen by the user when invoking Task::CreateNew(task_runner).
//  - Cannot share state with the outside world.
//  - The only form of communication is via On(MessageType) methods, that are
//    invoked when AsyncHandle::Send(MessageType) is invoked.
//  - It must be terminated explicitly by invoking Terminate(Result) by its own
//    logic (unless it's long lived). It keeps living even if all the
//    AsyncHandle(s) to it have been destroyed.
//
// Messages:
//  - Are plain C++ objects. They don't have any special logic.
//  - Must be move-able but not copiable.
//  - Must be thread safe, as they are exhcanged across different AsyncTasks
//    potentially living on different threads.
//
// AsyncHandle:
//  - It's a cheap handle to an AsyncTask (it's a wrapper around a shared_ptr).
//  - Can live on a different thread than the AsyncTask.
//  - Can be used to send messages to the AsyncTask and retrieve its termination
//    result.
//  - Can be used even after the AsyncTask has terminated and has been destroyed
//    (in which case Send() becomes a no-op).
//  - Can be copied an passed around other threads. This is convenient to pass
//    AsyncHandle(s) around as payload of messages.
//
// ControlBlock:
//  - Its design is inspired from std::shared_ptr control blocks.
//  - It decouples the lifecycles of AsyncTask with AsyncHandles.
//  - Allows to keep the AsyncTask result around, without keeping the whole
//    AsyncTask itself alive.
//  - Encapsulates all the complexity of the thread-safe logic of an AsyncTask
//    (which otherwise lives on a single thread).
//  - Is destroyed when the AsyncTask calls Terminate and all the AsyncHandle(s)
//    to it are destroyed. Can be destroyed on any thread.
//  - Owns the lifetime of AsyncTask. ControlBlock always outlives AsyncTask.
//  - The construction order is always: ControlBlock -> AsyncTask.
//  - The destruction order is always: AsyncTask -> ControlBlock.
//  - Both AsyncTask and AsyncHandle have shared_ptr(s) to ControlBlock.
//
// A note on TaskRunner*: Here we assume that TaskRunner(s) are indefinitely
// lived, and hence we only keep raw pointers to TaskRunner*. Why?
// - Because in practice we'll probably only have long-lived threads in
//   our codebase.
// - Doing otherwise requires the extra complexity of a TaskRunnerProxy AND
//   opens a further dilemma on top: if a thread can be ephemeral and
//   die all of a sudden, how and when do we destroy the objects that live on
//   that thread? Or are we going to leak them? If we go there, then we need to
//   add some TaskRunner::OnBeforeTerminate and register the destruction of
//   all the AsyncTasks. But then we get into destruction order, deps etc.
//   It's frankly a lot of extra cognitive complexity.

namespace perfetto::base {

// The base class for all messages (and results). This is only needed because
// we need a common virtual dtor do destroy messages when the ControlBlock is
// destroyed.
class AsyncMessageBase {
 public:
  AsyncMessageBase() = default;
  virtual ~AsyncMessageBase();
};

// The base class for the immutable attrs of an AsyncTask that can be accessed
// directly through the AsyncHandle::attrs(). This is needed for having a
// type-erased common dtor.
class AsyncTaskReadonlyAttrs {
 public:
  virtual ~AsyncTaskReadonlyAttrs();
};

class AsyncTask_ControlBlock;

template <typename T, typename ResultType, typename AttrsType>
class AsyncTask;

template <typename T>
class OptionalMsg : public AsyncMessageBase {
 public:
  explicit OptionalMsg(std::nullptr_t) : msg_(nullptr) {}
  explicit OptionalMsg(T m) : msg_(new T(std::move(m))) {}
  bool has_value() const { return !!msg_; }
  T* operator->() { return msg_.get(); }
  T& operator*() { return *msg_; }

 private:
  std::unique_ptr<T> msg_;
};

// This is used by AsyncMessageWithReply to get notified about the early
// termination of the sender.
class M_SenderTerminated : public AsyncMessageBase {};

class AsyncTaskBase {
 protected:
  friend class AsyncHandleBase;
  friend class AsyncTask_ControlBlock;
  friend std::unique_ptr<AsyncTaskBase>::deleter_type;

  AsyncTaskBase();
  virtual ~AsyncTaskBase();

  // No move or copy.
  AsyncTaskBase(const AsyncTaskBase&) = delete;
  AsyncTaskBase& operator=(const AsyncTaskBase&) = delete;
  AsyncTaskBase(AsyncTaskBase&&) = delete;
  AsyncTaskBase& operator=(AsyncTaskBase&&) = delete;

  TaskRunner* task_runner() const;

  // Like TaskRunner::PostDelayedTask, but allows to safely capture [this] as
  // the task will be run only if the current AsyncTask is not terminated.
  void PostDelayedTask(std::function<void()>, uint32_t timeout_ms);

  // ControlBlock owns the lifetime of AsyncTask (via a unique_ptr). They live
  // on the same TaskRunner. If  AsyncTask is alive, then its control block must
  // be alive too.
  // The AsyncTask is destroyed via a call to AsyncTask::Terminate(), where the
  // following happens:
  // - ControlBlock::Terminate() posts a `delete async_task (this obj)` on the
  //   task runner.
  // - Until that task runs, the ControlBlock stays alive, because of this
  //   shared_ptr.
  // - In a subsequent task, the AsyncTask is destroyed (on the right thread).
  // - The dtor of AsyncTask resets this shared_ptr.
  // - If there is no outstanding AsyncHandle to this task, the ControlBlock is
  //   destroyed now. Otherwise it's destroyed when the last AsyncHandle goes
  //   away.
  std::shared_ptr<AsyncTask_ControlBlock> control_block_;
};

// The portion of an AsyncTask which outlives the task after its termination.
// It mainly holds the return value, so AsyncHandle can later join on it.
// This is decoupled from the lifetime of the actual AsyncTask for two reasons:
// 1) To make sure we can destroy the AsyncTask soon after its termination, and
//    not keep everything lingering until a handle has joined on it.
// 2) Because this class is accessed by different threads, while AsyncTask
//    lives entirely on the thread where it was initially created.
class AsyncTask_ControlBlock {
 public:
  // Creates an empty control block. Use Attach() to attach to an AsyncTask.
  // Attrs can be null if creating a detached control block that will be
  // attached later.
  explicit AsyncTask_ControlBlock(std::shared_ptr<AsyncTaskReadonlyAttrs> attrs)
      : attrs_(std::move(attrs)) {}

  // The ControlBlock can be destroyed on any thread because it's used via
  // shared_ptr and is referenced by AsyncHandle that can live anywhere.
  ~AsyncTask_ControlBlock();

  // Attaches the ControlBlock to a task running on the given TaskRunner.
  // Attach can work in thwo mode:
  // - Owned (most frequent case): both the raw and unique_ptr point to the
  //   same object.
  // - Non owned (the caller owns the lifecycle of the AsyncTask): the
  //   unique_ptr is null and only the raw ptr is set.
  void Attach(TaskRunner*, AsyncTaskBase*, std::unique_ptr<AsyncTaskBase>);

  // Can be called from any thread.
  // The AsyncMessageBase* passed to the `continuation()` call must be consumed
  // or std::move()-d immediately, as it will be destroyed soon after the call.
  void RegisterContinuation(std::function<void(AsyncMessageBase*)>);

  // Must be called by the AsyncTask.
  void Terminate(std::shared_ptr<AsyncMessageBase> result);

  // This function should be called only by AsyncHandle::Send().
  // `f` is guaranteed to run only when the ControlBlock is attached to a
  // valid AsyncTask. However, the passed `f` needs to check that the task has
  // not terminated in the meanwhile.
  // Can be called from any thread.
  void EnqueueTask(std::function<void()> f, uint32_t delay_ms = 0);

  struct TerminationTask {
    TaskRunner* task_runner;
    std::function<void()> task;
  };
  void EnqueueTerminationTask(TerminationTask);

  // Can be called only once during initialization.
  void SetAttrs(std::shared_ptr<AsyncTaskReadonlyAttrs> attrs) {
    PERFETTO_DCHECK(!attrs_);
    attrs_ = std::move(attrs);
  }

  AsyncTaskBase* task() const {
    PERFETTO_DCHECK(task_);
    return task_;
  }

  bool is_attached() {
    PERFETTO_DCHECK(!task_runner_ || task_runner_->RunsTasksOnCurrentThread());
    return state_ == kAttached;
  }

  TaskRunner* task_runner() const { return task_runner_; }
  const AsyncTaskReadonlyAttrs* attrs() const { return attrs_.get(); }
  bool owns_lifecycle_of_task() const { return !!task_owned_; }

 private:
  AsyncTask_ControlBlock(const AsyncTask_ControlBlock&) = delete;
  AsyncTask_ControlBlock& operator=(const AsyncTask_ControlBlock&) = delete;
  AsyncTask_ControlBlock(AsyncTask_ControlBlock&&) = delete;
  AsyncTask_ControlBlock& operator=(AsyncTask_ControlBlock&&) = delete;

  // Can be called from any thread. The caller has to hold `mutex_`.
  void MaybeDispatchResult(std::unique_lock<std::mutex>);

  // Can be null if terminated or detached.
  // If set, then also `task_runner_` must be set.
  enum State { kDetached = 0, kAttached, kTerminated };

  // This mutex guards changes to the `state_` against other threads invoking
  // thread-safe methods like EnqueueTask, which depend on the state.
  std::mutex mutex_;

  // Any changes to `state_` must happen on `task_runner_` and hold `mutex_`.
  State state_ = kDetached;
  TaskRunner* task_runner_ = nullptr;  // Where the AsyncTask lives.

  // task_ and task_owned_ always point to the same object. The only exception
  // is the cases when task_owned_ is nullptr, where the lifecycle of the
  // AsyncTask is owned explicitly outside and not via CreateNew().
  AsyncTaskBase* task_ = nullptr;
  std::unique_ptr<AsyncTaskBase> task_owned_;
  std::shared_ptr<AsyncMessageBase> result_;

  // Stores the callback passed to Then().
  std::function<void(AsyncMessageBase*)> continuation_;

  // Used only when `state_` == kDetached and new messages come in.
  struct QueuedTask {
    std::function<void()> task;
    int64_t deadline_ms = 0;  // 0: immediate task; future: GetWallTimeMs() + X.
  };
  std::list<QueuedTask> task_queue_detached_;

  // Queue of tasks that will be fired when the Terminate() is called. This is
  // used to implement the feature "send a nullopt reply if the endpoint
  // terminated before replying" of SendWithReply().
  std::list<TerminationTask> termination_tasks_;

  std::shared_ptr<AsyncTaskReadonlyAttrs> attrs_;
};

// A handle to AsyncTask(s). It decouples the lifetie of the AsyncTask and its
// clients. It allows to send messages and retrieve the result of an AsyncTask
// dealing with the fact that meanwhile the AsyncTask has been destroyed.
template <typename T>
class AsyncHandle {
 public:
  // Creates a handle to a detached ControlBlock (i.e. a ControlBlock that has
  // no task attached to it yet). This is useful in two cases:
  // - The trivial case when an empty AsyncHandle is created as a member field
  //   of a struct and populated later. In this case the detached CB is useless
  //   and could be just nullptr.
  // - The case where the handle is passed as an argument of a message to
  //   another AsyncTask B, and B spawns a new AsyncTask C and attaches the
  //   passed handle to C. This is used to request services to another task and
  //   be able to retrieve their results.
  AsyncHandle() : control_block_(new AsyncTask_ControlBlock(nullptr)) {}

  explicit AsyncHandle(std::shared_ptr<AsyncTask_ControlBlock> cb)
      : control_block_(std::move(cb)) {
    static_assert(std::is_base_of_v<AsyncTaskBase, T>);
  }

  // Allow copy and move of handles.
  AsyncHandle(const AsyncHandle&) noexcept = default;
  AsyncHandle& operator=(const AsyncHandle&) noexcept = default;
  AsyncHandle(AsyncHandle&&) noexcept = default;
  AsyncHandle& operator=(AsyncHandle&&) noexcept = default;

  template <typename M>
  void SendDelayed(M msg, uint32_t delay_ms) const {
    // Technically we don't need a shared_ptr for msg, it could be a unique_ptr.
    // Unfortunately PostTask(std::function) doesn't support move-only types.
    control_block_->EnqueueTask(
        [control_block = control_block_,
         msg_sharedptr = std::make_shared<M>(std::move(msg))]() {
          // This task runs on the same thread of AsyncTask and its
          // ControlBlock. We need this check because the AsyncTask might be
          // destroyed in between the call to EnqueueTask and the moment when
          // this task is invoked.
          if (control_block->is_attached())
            static_cast<T*>(control_block->task())
                ->On(std::move(*msg_sharedptr));
        },
        delay_ms);
  }

  template <typename M>
  inline void Send(M msg) const {
    SendDelayed(std::move(msg), 0);
  }

  // Sends a message and returns an AsyncTask to wait for the result.
  // The outbound message must be of type MessageWithReply<ReplyType>.
  // `task_runner` defines where the AsyncTask that handles the reply should
  // run, i.e. on which thread the reply will be processed when calling .Then().
  // MWR must be an AsyncMessageWithReply<ReplyType>
  // If either the destination task terminates (i.e. the one that is supposed to
  // send the reply) or the timeout expires (only if `timeout_ms` > 0), the
  // OptionalMsg<reply> will return a null reply, signifying failure.
  //
  // Example usage:
  // AsyncHandle<Svc> svc;
  // svc.SendWithReply(OutboundMessage(...), task_runner())
  //     .Then([] (OptionalMsg<ReplyMessage> reply) { ... });
  // Note that the .Then() as usual will run in a future task, so capturing
  // anything by reference is a very bad idea. Any state that needs to be
  // propagated in the continuation should be captured by copy or wrapped in
  // a shared_ptr.
  template <typename MWR>
  AsyncHandle<typename MWR::Task> SendWithReply(MWR msg,
                                                TaskRunner* task_runner,
                                                uint32_t timeout_ms = 0) const {
    auto task_handle = MWR::Task::CreateNew(task_runner);
    msg.reply = task_handle;
    Send(std::move(msg));
    if (timeout_ms > 0)
      task_handle.SendDelayed(M_SenderTerminated(), timeout_ms);
    control_block_->EnqueueTerminationTask(
        AsyncTask_ControlBlock::TerminationTask{
            task_runner, [task_handle]() mutable {
              task_handle.Send(M_SenderTerminated());
            }});
    return task_handle;
  }

  // When the current task terminates, its result is Sent to another task
  // (`handle`). This is used to chain AsyncTasks together.
  template <
      typename Target,
      typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, Target>>>
  void SendTerminationResultTo(AsyncHandle<Target> target) {
    // The passed continuation will be called on the thread where the current
    // AsyncTask lives (NOT `target`). However the target.Send(), under the
    // hoods, will take care of the PostTask + lifetime checks.
    control_block_->RegisterContinuation(
        [target](AsyncMessageBase* result) mutable {
          target.Send(std::move(*static_cast<typename T::Result*>(result)));
        });
  }

  // This is an alternative to SendTerminationResultTo(). When the current task
  // terminates, it invokes `continuation` passing the result. `continuation`
  // will be invoked on the thread where the AsyncTask lives.
  // This function should be used very rarely (e.g., in the main()) where the
  // caller is NOT an AsyncTask.
  // ContinuationFunction must be a std::function<void(Result)>.
  template <typename ContinuationFunction>
  void Then(ContinuationFunction continuation) {
    control_block_->RegisterContinuation(
        [continuation](AsyncMessageBase* result) mutable {
          continuation(std::move(*static_cast<typename T::Result*>(result)));
        });
  }

  // This is like Then() but invokes the continuation only if the passed tasked
  // is still alive. The handle must live on the same task_runner where the
  // call is made. This allows safely capturing [this] in the continuation.
  template <typename OtherTask, typename ContinuationFunction>
  void ThenSafe(AsyncHandle<OtherTask> h, ContinuationFunction continuation) {
    control_block_->RegisterContinuation(
        [continuation, h](AsyncMessageBase* result) mutable {
          // is_attached DCHECKS that task_runner.RunsTasksOnCurrentThread()
          if (h.is_attached())
            continuation(std::move(*static_cast<typename T::Result*>(result)));
        });
  }

  // The template U=T is here to allow forward-declarations. When we
  // fwd-declared T and create AsyncHandle<T>, at that point we don't know
  // T::AsyncAttrs. Instead by doing U=T we defer the check to the point where
  // the attrs() call is places (usually in a .cc file).
  template <typename U = T>
  const typename U::AsyncAttrs& attrs() const {
    static_assert(std::is_same_v<U, T>);
    if (!control_block_->attrs())
      PERFETTO_FATAL("Null on cb %p", static_cast<void*>(control_block_.get()));
    PERFETTO_DCHECK(control_block_->attrs());
    return *static_cast<const typename U::AsyncAttrs*>(control_block_->attrs());
  }

  bool is_attached() const {
    return control_block_ && control_block_->is_attached();
  }

  std::shared_ptr<AsyncTask_ControlBlock> control_block() {
    return control_block_;
  }

  // For using with set / map / unordered_map .
  bool operator==(const AsyncHandle<T>& other) const {
    return other.control_block_ == control_block_;
  }
  bool operator!=(const AsyncHandle<T>& other) const {
    return !(*this == other);
  }
  bool operator<(const AsyncHandle<T>& other) const {
    return reinterpret_cast<uintptr_t>(control_block_.get()) <
           reinterpret_cast<uintptr_t>(other.control_block_.get());
  }

 private:
  // Make AsyncHandle<X> friend of AsyncHandle<Y> for any X and Y. This is
  // needed for the EnqueueTerminationTask() logic in SendWithReply().
  template <typename X>
  friend class AsyncHandle;

  std::shared_ptr<AsyncTask_ControlBlock> control_block_;
};

template <typename AttrsType>
std::shared_ptr<AttrsType> NewAttrs() {
  static_assert(std::is_base_of_v<AsyncTaskReadonlyAttrs, AttrsType>);
  return std::make_shared<AttrsType>();
}

template <typename T,
          typename ResultType = AsyncMessageBase,
          typename AttrsType = AsyncTaskReadonlyAttrs>
class AsyncTask : public AsyncTaskBase {
 public:
  using AsyncAttrs = AttrsType;
  using Result = ResultType;

  static AsyncHandle<T> CreateNew(
      TaskRunner* task_runner,
      std::shared_ptr<AttrsType> attrs = NewAttrs<AttrsType>()) {
    static_assert(std::is_base_of_v<AsyncTaskReadonlyAttrs, AttrsType>);
    return CreateInternal(task_runner, std::make_shared<AsyncTask_ControlBlock>(
                                           std::move(attrs)));
  }

  // Creates a new AsyncTask attaching it to the control block of the passed
  // handle.
  static AsyncHandle<T> CreateNew(
      TaskRunner* task_runner,
      AsyncHandle<T> detached_handle,
      std::shared_ptr<AttrsType> attrs = NewAttrs<AttrsType>()) {
    PERFETTO_DCHECK(detached_handle.control_block());
    detached_handle.control_block()->SetAttrs(std::move(attrs));
    return CreateInternal(task_runner, detached_handle.control_block());
  }

  // (Unmanaged lifecycle case) Creates an AsyncHandle from an existing
  // instance. The caller is responsible for taking care of destroying the
  // `task` on the `task_runner`. Terminate() can be called before the
  // destruction. If not called, any handle.Then() continuation will stay
  // unresolved.
  // TODO(primiano): we could avoid the latter edge case by making the
  // continuation arg optional. As a matter of facts, however, the only case
  // when we are planning to use this is for Consumer and Producer tasks (where
  // the IPC layer owns the lifecycle of the Endpoint obj) for which the return
  // message is just void (i.e. nobody awaits for its result).
  static AsyncHandle<T> AttachToExisting(
      TaskRunner* task_runner,
      AsyncTask* task,
      std::shared_ptr<AttrsType> attrs = NewAttrs<AttrsType>()) {
    PERFETTO_DCHECK(task_runner->RunsTasksOnCurrentThread());
    PERFETTO_CHECK(!task->control_block_);
    auto control_block =
        std::make_shared<AsyncTask_ControlBlock>(std::move(attrs));
    control_block->Attach(task_runner, task, nullptr);
    task->control_block_ = control_block;
    return AsyncHandle<T>(control_block);
  }

 protected:
  using AsyncTaskBase::PostDelayedTask;

  AsyncHandle<T> GetHandleToSelf() { return AsyncHandle<T>(control_block_); }

  const AttrsType& attrs() const {
    return *static_cast<const AttrsType*>(control_block_->attrs());
  }
  base::TaskRunner* task_runner() { return control_block_->task_runner(); }

  void Terminate(ResultType res) {
    // Why do we wrap the result into a shared_ptr and move its content here?
    // We want result to be a move-only type (because copyable types can be
    // problematic for the user). The result is posted across threads and we
    // don't know the type and sizeof of it. As such we have two options:
    // 1. Create a new result on the heap and std::move the passed one (what we
    //    are doing).
    // 2. Require that the argument of Terminate is a shared_ptr<Result> in the
    //    first place. This works and involves even less overhead but makes
    //    the client code that uses async.h less nice to look at.
    control_block_->Terminate(std::make_shared<ResultType>(std::move(res)));

    // Do not add any other code here, below or above. The logic in
    // SendWithReply() which does `task_handle.control_block_->Terminate(...)`
    // assumes that AsyncHandle::Terminate is equivalent to call directly
    // ControlBlock::Terminate()
  }

 private:
  static AsyncHandle<T> CreateInternal(
      TaskRunner* task_runner,
      std::shared_ptr<AsyncTask_ControlBlock> control_block) {
    AsyncHandle<T> handle(control_block);
    task_runner->PostTask(
        [task_runner, control_block = std::move(control_block)] {
          PERFETTO_DCHECK(!control_block->is_attached());
          std::unique_ptr<T> async_task = std::make_unique<T>();
          async_task->control_block_ = control_block;
          control_block->Attach(task_runner, async_task.get(),
                                std::move(async_task));
        });
    return handle;
  }
};

template <typename R>
class AsyncMessageWithReply : public AsyncMessageBase {
 public:
  struct Task : public AsyncTask<Task, OptionalMsg<R>> {
    void On(R msg) {
      static_assert(std::is_base_of_v<AsyncMessageBase, R>);
      this->Terminate(OptionalMsg<R>(std::move(msg)));
    }
    void On(M_SenderTerminated) { this->Terminate(OptionalMsg<R>(nullptr)); }
  };

  using ReplyType = R;
  using Handle = AsyncHandle<Task>;

  AsyncHandle<Task> reply;
};

template <typename T,
          typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, T>>>
struct AsyncJoinResult : public AsyncMessageBase {
  explicit AsyncJoinResult(std::list<typename T::Result> r)
      : results(std::move(r)) {}
  std::list<typename T::Result> results;
};

template <typename T,
          typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, T>>>
class AsyncJoinTask : public AsyncTask<AsyncJoinTask<T>, AsyncJoinResult<T>> {
 public:
  struct Req : public AsyncMessageBase {
    explicit Req(std::list<AsyncHandle<T>> t) : tasks(std::move(t)) {}
    std::list<AsyncHandle<T>> tasks;
  };

  void On(Req req) {
    reqs_sent_ = req.tasks.size();
    if (reqs_sent_ == 0) {
      this->Terminate(AsyncJoinResult<T>(std::list<typename T::Result>()));
      return;
    }
    for (AsyncHandle<T>& t : req.tasks) {
      t.SendTerminationResultTo(this->GetHandleToSelf());
    }
  }

  void On(typename T::Result res) {
    results_.emplace_back(std::move(res));
    PERFETTO_DCHECK(results_.size() <= reqs_sent_);
    if (results_.size() == reqs_sent_) {
      this->Terminate(AsyncJoinResult<T>(std::move(results_)));
    }
  }

 private:
  size_t reqs_sent_ = 0;
  std::list<typename T::Result> results_;
};

template <typename T,
          typename = std::enable_if_t<std::is_base_of_v<AsyncTaskBase, T>>>
class AsyncJoin {
 public:
  using ResultList = std::list<typename T::Result>;
  void Add(AsyncHandle<T> task) { tasks_.emplace_back(std::move(task)); }

  void WaitAll(TaskRunner* tr, std::function<void(ResultList)> continuation) {
    AsyncHandle<AsyncJoinTask<T>> joiner = AsyncJoinTask<T>::CreateNew(tr);
    joiner.Send((typename AsyncJoinTask<T>::Req)(std::move(tasks_)));
    joiner.Then([continuation](typename AsyncJoinTask<T>::Result res) {
      continuation(std::move(res.results));
    });
  }

 private:
  std::list<AsyncHandle<T>> tasks_;
  ResultList results_;
};

}  // namespace perfetto::base

// TODO DNS: if I send a SendWithReply and nobody replies with msg.reply.send(),
// does the task leak and live forever? I think so. SendWithReply sounds
// dangerous then and I should switch to promises.
// Or at least make the MessageWithReply RAII so it auto rejects the reply if
// nobody deals with it.

#endif  // INCLUDE_PERFETTO_EXT_BASE_ASYNC_H_
