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

#include "perfetto/ext/base/async.h"

#include <atomic>
#include <vector>

#include "perfetto/base/thread_utils.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "perfetto/ext/base/waitable_event.h"
#include "src/base/test/test_task_runner.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::base {
namespace {

// An message-passing based calculator. Operations must be pushed before
// operands, e.g.: "(2 - 1) + 5" should be pushed as [+,-,2,1,5].
class Calc : public AsyncTask<Calc> {
 public:
  struct Operand : public AsyncMessageBase {
    explicit Operand(int v) : val(v) {}
    int val;
  };
  struct Add : public AsyncMessageBase {};
  struct Sub : public AsyncMessageBase {};
  struct Crash : public AsyncMessageBase {};
  struct RegisterCalcDtor : public AsyncMessageBase {
    explicit RegisterCalcDtor(base::WaitableEvent* e) : evt(e) {}
    base::WaitableEvent* evt;
  };
  struct RegisterResultDtor : public AsyncMessageBase {
    explicit RegisterResultDtor(base::WaitableEvent* e, std::atomic<int>* c)
        : evt(e), cnt(c) {}
    base::WaitableEvent* evt;
    std::atomic<int>* cnt;
  };
  struct Result : public Operand {
    Result(int v, RegisterResultDtor d) : Operand(v), dtor_notif_(d) {}

    // No copy.
    Result(const Result&) = delete;
    Result& operator=(const Result&) = delete;

    // Move ctor ok.
    Result(Result&& other) noexcept : Operand(other) {
      dtor_notif_ = other.dtor_notif_;
      other.dtor_notif_ = RegisterResultDtor(nullptr, nullptr);
    }
    Result& operator=(Result&&) = delete;  // Move assignment not needed.

    ~Result() override {
      if (dtor_notif_.cnt)
        dtor_notif_.cnt->fetch_add(1);
      if (dtor_notif_.evt)
        dtor_notif_.evt->Notify();
    }
    RegisterResultDtor dtor_notif_{nullptr, nullptr};
  };

  ~Calc() override {
    PERFETTO_DCHECK_THREAD(thread_checker);
    if (notify_on_dtor_)
      notify_on_dtor_->Notify();
  }

  void On(Operand m) {
    PERFETTO_DCHECK_THREAD(thread_checker);
    operands_.push_back(m.val);
    DoMath();
  }

  void On(Add) {
    PERFETTO_DCHECK_THREAD(thread_checker);
    operations_.push_back('+');
  }

  void On(Sub) {
    PERFETTO_DCHECK_THREAD(thread_checker);
    operations_.push_back('-');
  }

  void On(RegisterCalcDtor d) { notify_on_dtor_ = d.evt; }
  void On(RegisterResultDtor d) { on_result_dtor_ = d; }
  void On(Crash) { PERFETTO_FATAL("Calculator crashed"); }

  void DoMath() {
    while (operands_.size() >= 2) {
      PERFETTO_CHECK(!operations_.empty());
      int o2 = operands_.back();
      operands_.pop_back();
      int o1 = operands_.back();
      operands_.pop_back();
      char op = operations_.back();
      operations_.pop_back();

      if (op == '+') {
        operands_.push_back(o1 + o2);
      } else if (op == '-') {
        operands_.push_back(o1 - o2);
      }
      if (operations_.empty() && operands_.size() == 1) {
        Terminate(Result(operands_.back(), on_result_dtor_));
      }
    }  // while (operations_.size() >= 2)
  }

  std::vector<char> operations_;
  std::vector<int> operands_;
  base::WaitableEvent* notify_on_dtor_ = nullptr;
  RegisterResultDtor on_result_dtor_{nullptr, nullptr};
  base::ThreadChecker thread_checker;
};

TEST(AsyncTest, CalcTask) {
  auto ttr = base::ThreadTaskRunner::CreateAndStart("ttr1");
  base::WaitableEvent evt;
  std::atomic<int> result{0};

  // This block is to ensure that the AsyncHandle is destroyed immediately after
  // the Then() call. This is to trigger edge cases on destruction.
  {
    AsyncHandle<Calc> calc1 = Calc::CreateNew(&ttr);
    calc1.Then([&evt, &result](Calc::Result r) {
      result = r.val;
      evt.Notify();
    });
    calc1.Send(Calc::Add());
    calc1.Send(Calc::Sub());
    calc1.Send(Calc::Operand(3));
    calc1.Send(Calc::Operand(2));
    calc1.Send(Calc::Operand(5));  // Terminate() is triggered here.
    calc1.Send(Calc::Crash());     // This should be ignored.
  }

  evt.Wait();
  ASSERT_EQ(result, (3 - 2) + 5);
}

// Checks the logic that holds onto the result after it is terminated, and
// allows Then() to register after the fact and still receive the result.
TEST(AsyncTest, ThenCalledAfterTermination) {
  auto ttr = base::ThreadTaskRunner::CreateAndStart("ttr1");
  base::WaitableEvent result_evt;
  base::WaitableEvent task_dtor;
  std::atomic<int> result{0};

  AsyncHandle<Calc> calc1 = Calc::CreateNew(&ttr);
  calc1.Send(Calc::RegisterCalcDtor(&task_dtor));
  calc1.Send(Calc::Add());
  calc1.Send(Calc::Operand(1));
  calc1.Send(Calc::Operand(2));  // Triggers the Terminate() call.
  calc1.Send(Calc::Crash());     // Should be ignored.

  // Waits that Calc is destroyed. It is perfectly valid to keep operating on
  // the AsyncHanlde.
  task_dtor.Wait();

  calc1.Send(Calc::Crash());  // Should be ignored.

  calc1.Then([&result_evt, &result](Calc::Result r) {
    result = r.val;
    result_evt.Notify();
  });
  calc1.Send(Calc::Crash());  // Should be ignored.

  result_evt.Wait();
  ASSERT_EQ(result, 1 + 2);
}

// Checks that the result object is destroyed if nobody has registered a
// continuation with Then() or SendTerminationResultTo().
TEST(AsyncTest, DestroyResultIfNoListeners) {
  auto ttr = base::ThreadTaskRunner::CreateAndStart("ttr1");
  base::WaitableEvent result_dtor_evt;
  std::atomic<int> result_dtor_called{0};

  {
    AsyncHandle<Calc> calc1 = Calc::CreateNew(&ttr);
    calc1.Send(Calc::RegisterResultDtor(&result_dtor_evt, &result_dtor_called));
    calc1.Send(Calc::Add());
    calc1.Send(Calc::Operand(1));
    calc1.Send(Calc::Operand(2));  // Triggers the Terminate() call.
    calc1.Send(Calc::Crash());     // Should be ignored.

    // The dtor should not be called yet at this point, because AsyncHandle is
    // stil holding onto it.
    ttr.PostTaskAndWaitForTesting(
        [&] { ASSERT_EQ(result_dtor_called.load(), 0); });
  }

  // The following should happen here:
  // - The Add() operation triggers a Terminate() call.
  // - Terminate stores the results in the ControlBlock and posts a deletion
  //   of the task.
  // - The control block is not destroyed yet, because of the AsyncHandle.
  // - The AsyncHandle goes out of scope when the block ends.
  // - Eventually one between (AsyncHandle dtor) or (the deletion task) arrives
  //   first (we can't tell which one) and destroy the ControlBlock.
  // - The ControlBlock (and the result) can be destroyed on either thread.
  result_dtor_evt.Wait();
  ASSERT_EQ(result_dtor_called.load(), 1);
}

TEST(AsyncTest, ChainedCalcs) {
  auto ttr1 = base::ThreadTaskRunner::CreateAndStart("ttr1");
  auto ttr2 = base::ThreadTaskRunner::CreateAndStart("ttr2");
  AsyncHandle<Calc> calc1 = Calc::CreateNew(&ttr1);
  AsyncHandle<Calc> calc2 = Calc::CreateNew(&ttr2);
  AsyncHandle<Calc> calc3 = Calc::CreateNew(&ttr1);

  calc3.Send(Calc::Add());

  calc1.SendTerminationResultTo(calc3);
  calc1.Send(Calc::Sub());
  calc1.Send(Calc::Operand(3));
  calc1.Send(Calc::Operand(1));
  // calc1 will send 2 to calc3

  calc2.SendTerminationResultTo(calc3);
  calc2.Send(Calc::Sub());
  calc2.Send(Calc::Operand(5));
  calc2.Send(Calc::Operand(1));
  // calc2 will send 4 to calc3

  base::WaitableEvent result_evt;
  std::atomic<int> result{0};
  calc3.Then([&](Calc::Result r) {
    result = r.val;
    result_evt.Notify();
  });
  result_evt.Wait();
  ASSERT_EQ(2 + 4, result.load());
}

class RandomRouter : public AsyncTask<RandomRouter> {
 public:
  struct Result : public AsyncMessageBase {
    int max_hops = 0;
    int hops = 0;
    std::vector<AsyncHandle<RandomRouter>> routers;
  };
  using PingMsg = Result;

  void On(PingMsg msg) {
    EXPECT_LE(msg.hops, msg.max_hops);
    if (msg.hops == msg.max_hops) {
      Terminate(std::move(msg));
      return;
    }
    size_t next_idx = static_cast<size_t>(msg.hops) % msg.routers.size();
    AsyncHandle<RandomRouter> next_hop = msg.routers[next_idx];
    ++msg.hops;
    next_hop.Send(std::move(msg));
  }
};

// Checks that AsyncHandle(s) can be passed around in message to send messages
// to each other.
TEST(AsyncTest, HandlePassing) {
  std::list<base::ThreadTaskRunner> threads;
  std::vector<AsyncHandle<RandomRouter>> routers;
  base::WaitableEvent result_evt;
  std::atomic<int> result{0};
  std::atomic<int> num_terminations{0};

  static constexpr int kMaxHops = 128;
  static constexpr int kNumRouters = 3;
  for (int i = 0; i < kNumRouters; i++) {
    threads.emplace_back(base::ThreadTaskRunner::CreateAndStart("ttr"));
    routers.emplace_back(RandomRouter::CreateNew(&threads.back()));
    routers.back().Then([&](RandomRouter::Result r) {
      ASSERT_EQ(num_terminations, 0);
      ASSERT_EQ(result, 0);
      result = r.hops;
      ++num_terminations;
      result_evt.Notify();
    });
  }

  RandomRouter::PingMsg msg;
  msg.max_hops = kMaxHops;
  msg.routers = routers;
  routers[0].Send(msg);

  result_evt.Wait();
  for (auto& thd : threads) {
    // Linearize with all threads to let them run any spurious tasks.
    // It's not necessary for the success of the test but can help unvealing
    // races when more than one router sends the termination message.
    thd.PostTaskAndWaitForTesting([] {});
  }
  EXPECT_EQ(result, kMaxHops);

  // Only one router should get the message that reaches max_hop.
  EXPECT_EQ(num_terminations, 1);
}

// The test below showcases how an empty/unbound AsyncHandle can be passed as
// input argument in a Message and get bound to a new AsyncTask that gets
// created in reaction to the message.
// In the example below, there are three actors:
// 1. The test main thread: invokes TracingSvc::Flush and passes an handle.
//    This handle will be bound to the new AsyncTask created in step 3.
// 2. TracingSvc::BeginFlush, which in turns creates a new FlushTask for each
//    BeginFlush message received, binding the passed AsyncHandle.
// 3. FlushTask which mimic the actual flush work.
class FlushTask : public AsyncTask<FlushTask> {
 public:
  struct Result : public AsyncMessageBase {
    explicit Result(int fr) { flush_result = fr; }
    int flush_result = 0;
  };
  struct Start : public AsyncMessageBase {
    explicit Start(int args) : flush_args(args) {}
    int flush_args = 0;
  };

  void On(Start msg) { Terminate(Result{msg.flush_args * 2}); }
};

class TracingSvc : public AsyncTask<TracingSvc> {
 public:
  using Result = AsyncMessageBase;  // Unused.

  struct BeginFlush : public AsyncMessageBase {
    AsyncHandle<FlushTask> detached_handle;
    int flush_args;
  };

  void On(BeginFlush msg) {
    // Creates a new FlushTask but binds it to the message handle passed in
    // input in msg.detached_handle.
    AsyncHandle<FlushTask> flush_task =
        FlushTask::CreateNew(task_runner(), msg.detached_handle);
    flush_task.Send(FlushTask::Start(msg.flush_args));
  }
};

TEST(AsyncTest, PassUnboundHandleAsInputArg) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("ttr1");
  AsyncHandle<TracingSvc> tracing_svc = TracingSvc::CreateNew(&aux_thread);
  AsyncHandle<FlushTask> flush_task;
  TracingSvc::BeginFlush flush_args;
  flush_args.flush_args = 42;
  flush_args.detached_handle = flush_task;
  tracing_svc.Send(std::move(flush_args));

  auto flush_acked = main_thread.CreateCheckpoint("flush_acked");
  std::atomic<int> flush_result;
  flush_task.Then([&](FlushTask::Result res) {
    flush_result = res.flush_result;
    main_thread.PostTask(flush_acked);
  });

  main_thread.RunUntilCheckpoint("flush_acked");
  ASSERT_EQ(flush_result, 42 * 2);
}

}  // namespace
}  // namespace perfetto::base
