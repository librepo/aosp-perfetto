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
#include "src/base/test/test_task_runner.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::base {
namespace {

using ::testing::ElementsAreArray;
using ::testing::Field;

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
    explicit RegisterCalcDtor(std::function<void()> cb) : dtor_cb(cb) {}
    std::function<void()> dtor_cb;
  };
  struct RegisterResultDtor : public AsyncMessageBase {
    explicit RegisterResultDtor(std::function<void()> cb) : result_cb(cb) {}
    std::function<void()> result_cb;
  };
  struct Result : public Operand {
    Result(int v, std::function<void()> dtor_cb)
        : Operand(v), dtor_cb_(dtor_cb) {}

    // Move ctor ok.
    Result(Result&& other) noexcept : Operand(other) {
      dtor_cb_ = other.dtor_cb_;
      other.dtor_cb_ = nullptr;
    }
    Result& operator=(Result&&) = delete;       // Move assignment not needed.
    Result(const Result&) = delete;             // No copy.
    Result& operator=(const Result&) = delete;  // No copy.

    ~Result() override {
      if (dtor_cb_)
        dtor_cb_();
    }
    std::function<void()> dtor_cb_;
  };

  ~Calc() override {
    PERFETTO_DCHECK_THREAD(thread_checker);
    if (dtor_cb_)
      dtor_cb_();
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

  void On(RegisterCalcDtor msg) { dtor_cb_ = msg.dtor_cb; }
  void On(RegisterResultDtor msg) { result_dtor_cb_ = msg.result_cb; }
  void On(Crash) { GTEST_FAIL() << "Calculator crashed"; }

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
        Terminate(Result(operands_.back(), result_dtor_cb_));
      }
    }  // while (operations_.size() >= 2)
  }

  std::vector<char> operations_;
  std::vector<int> operands_;
  std::function<void()> dtor_cb_;
  std::function<void()> result_dtor_cb_;
  base::ThreadChecker thread_checker;
};

TEST(AsyncTest, CalcTask) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");
  std::atomic<int> result{0};

  // This block is to ensure that the AsyncHandle is destroyed immediately after
  // the Then() call. This is to trigger edge cases on destruction.
  {
    AsyncHandle<Calc> calc1 = Calc::CreateNew(&aux_thread);
    auto on_result = main_thread.CreateCheckpoint("on_result");
    calc1.Then([&, on_result](Calc::Result r) {
      result = r.val;
      main_thread.PostTask(on_result);
    });
    calc1.Send(Calc::Add());
    calc1.Send(Calc::Sub());
    calc1.Send(Calc::Operand(3));
    calc1.Send(Calc::Operand(2));
    calc1.Send(Calc::Operand(5));  // Terminate() is triggered here.
    calc1.Send(Calc::Crash());     // This should be ignored.
  }

  main_thread.RunUntilCheckpoint("on_result");
  ASSERT_EQ(result, (3 - 2) + 5);
}

// Checks the logic that holds onto the result after it is terminated, and
// allows Then() to register after the fact and still receive the result.
TEST(AsyncTest, ThenCalledAfterTermination) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");
  std::atomic<int> result{0};

  auto calc_destroyed = main_thread.CreateCheckpoint("calc_destroyed");
  AsyncHandle<Calc> calc1 = Calc::CreateNew(&aux_thread);
  calc1.Send(
      Calc::RegisterCalcDtor([&] { main_thread.PostTask(calc_destroyed); }));
  calc1.Send(Calc::Add());
  calc1.Send(Calc::Operand(1));
  calc1.Send(Calc::Operand(2));  // Triggers the Terminate() call.
  calc1.Send(Calc::Crash());     // Should be ignored.

  // Waits that Calc is destroyed. It is perfectly valid to keep operating on
  // the AsyncHanlde.
  main_thread.RunUntilCheckpoint("calc_destroyed");

  calc1.Send(Calc::Crash());  // Should be ignored.

  auto on_result = main_thread.CreateCheckpoint("on_result");
  calc1.Then([&](Calc::Result msg) {
    result = msg.val;
    main_thread.PostTask(on_result);
  });
  calc1.Send(Calc::Crash());  // Should be ignored.

  main_thread.RunUntilCheckpoint("on_result");
  ASSERT_EQ(result, 1 + 2);
}

// Checks that the result object is destroyed if nobody has registered a
// continuation with Then() or SendTerminationResultTo().
TEST(AsyncTest, DestroyResultIfNoListeners) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");
  std::atomic<int> result_dtor_called{0};
  auto checkpoint = main_thread.CreateCheckpoint("result_destroyed");
  auto on_result_destroyed = [&] {
    ++result_dtor_called;
    main_thread.PostTask(checkpoint);
  };

  {
    AsyncHandle<Calc> calc1 = Calc::CreateNew(&aux_thread);
    calc1.Send(Calc::RegisterResultDtor(on_result_destroyed));
    calc1.Send(Calc::Add());
    calc1.Send(Calc::Operand(1));
    calc1.Send(Calc::Operand(2));  // Triggers the Terminate() call.
    calc1.Send(Calc::Crash());     // Should be ignored.

    // The dtor should not be called yet at this point, because AsyncHandle is
    // stil holding onto it.
    aux_thread.PostTaskAndWaitForTesting(
        [&] { ASSERT_EQ(result_dtor_called.load(), 0); });
  }

  // The following should happen here:
  // - The 2nd Operand triggers a Terminate() call.
  // - Terminate stores the results in the ControlBlock and posts a deletion
  //   of the task.
  // - The control block is not destroyed yet, because of the AsyncHandle.
  // - The AsyncHandle goes out of scope when the block ends.
  // - Eventually one between (AsyncHandle dtor) or (the deletion task) arrives
  //   first (we can't tell which one) and destroy the ControlBlock.
  // - The ControlBlock (and the result) can be destroyed on either thread.
  main_thread.RunUntilCheckpoint("result_destroyed");
  ASSERT_EQ(result_dtor_called.load(), 1);
}

TEST(AsyncTest, ChainedCalcs) {
  base::TestTaskRunner main_thread;
  auto aux_thread_1 = base::ThreadTaskRunner::CreateAndStart("aux_thread_1");
  auto aux_thread_2 = base::ThreadTaskRunner::CreateAndStart("aux_thread_2");
  AsyncHandle<Calc> calc1 = Calc::CreateNew(&aux_thread_1);
  AsyncHandle<Calc> calc2 = Calc::CreateNew(&aux_thread_2);
  AsyncHandle<Calc> calc3 = Calc::CreateNew(&aux_thread_1);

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

  auto on_result = main_thread.CreateCheckpoint("on_result");
  std::atomic<int> result{0};
  calc3.Then([&](Calc::Result r) {
    result = r.val;
    main_thread.PostTask(on_result);
  });
  main_thread.RunUntilCheckpoint("on_result");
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
  base::TestTaskRunner main_thread;
  std::list<base::ThreadTaskRunner> threads;
  std::vector<AsyncHandle<RandomRouter>> routers;
  std::atomic<int> result{0};
  std::atomic<int> num_terminations{0};

  static constexpr int kMaxHops = 128;
  static constexpr int kNumRouters = 3;
  auto on_result = main_thread.CreateCheckpoint("on_result");

  for (int i = 0; i < kNumRouters; i++) {
    threads.emplace_back(base::ThreadTaskRunner::CreateAndStart("ttr"));
    routers.emplace_back(RandomRouter::CreateNew(&threads.back()));
    routers.back().Then([&](RandomRouter::Result r) {
      ASSERT_EQ(num_terminations, 0);
      ASSERT_EQ(result, 0);
      result = r.hops;
      ++num_terminations;
      main_thread.PostTask(on_result);
    });
  }

  RandomRouter::PingMsg msg;
  msg.max_hops = kMaxHops;
  msg.routers = routers;
  routers[0].Send(msg);

  main_thread.RunUntilCheckpoint("on_result");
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
// 2. TracingSvc::StartNewFlushTask, which in turns creates a new FlushTask for
//    each StartNewFlushTask message received, binding the passed AsyncHandle.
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

  void On(Start msg) {
    // Pretend to do some flush-related work.
    Terminate(Result{msg.flush_args * 2});
  }
};

class TracingSvc : public AsyncTask<TracingSvc> {
 public:
  using Result = AsyncMessageBase;  // Unused.

  struct StartNewFlushTask : public AsyncMessageBase {
    AsyncHandle<FlushTask> detached_handle;
    int flush_args;
  };

  void On(StartNewFlushTask msg) {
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
  TracingSvc::StartNewFlushTask flush_args;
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

TEST(AsyncTest, ExplicitlyManagedLifetime_NoMessagesIfDestroyed) {
  base::TestTaskRunner main_thread;
  std::unique_ptr<Calc> calc_instance(new Calc());
  AsyncHandle<Calc> calc1 =
      Calc::AttachToExisting(&main_thread, calc_instance.get());
  calc_instance.reset();
  calc1.Send(Calc::Crash());
  main_thread.RunUntilIdle();
}

TEST(AsyncTest, ExplicitlyManagedLifetime) {
  base::TestTaskRunner main_thread;
  std::atomic<bool> allow_calc_dtor{false};
  std::atomic<int> result{0};

  std::unique_ptr<Calc> calc_instance(new Calc());
  AsyncHandle<Calc> calc1 =
      Calc::AttachToExisting(&main_thread, calc_instance.get());
  calc1.Send(Calc::RegisterCalcDtor([&] { PERFETTO_CHECK(allow_calc_dtor); }));
  calc1.Send(Calc::Add());
  calc1.Send(Calc::Operand(1));
  calc1.Send(Calc::Operand(2));  // Triggers the Terminate() call.
  calc1.Send(Calc::Crash());     // Should be ignored.

  // At this point calc is terminated but not destroyed, because its lifecycle
  // is in our hands.

  auto on_result = main_thread.CreateCheckpoint("on_result");
  calc1.Then([&](Calc::Result msg) {
    result = msg.val;
    main_thread.PostTask(on_result);
  });
  calc1.Send(Calc::Crash());  // Should be ignored.

  main_thread.RunUntilCheckpoint("on_result");
  ASSERT_EQ(result, 1 + 2);

  // Actually destroy the Calc instance.
  allow_calc_dtor = true;
  calc_instance.reset();
  main_thread.RunUntilIdle();
  calc1.Send(Calc::Crash());  // Should be ignored.
  main_thread.RunUntilIdle();
}

TEST(AsyncTest, AsyncJoin) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");
  std::list<AsyncHandle<Calc>> calcs;
  calcs.emplace_back(Calc::CreateNew(&aux_thread));
  calcs.emplace_back(Calc::CreateNew(&aux_thread));
  calcs.emplace_back(Calc::CreateNew(&aux_thread));

  AsyncJoin<Calc> j;
  for (auto& handle : calcs)
    j.Add(handle);

  int i = 0;
  for (auto& handle : calcs) {
    handle.Send(Calc::Add());
    handle.Send(Calc::Operand(++i));
    handle.Send(Calc::Operand(++i));
  }
  auto all_done = main_thread.CreateCheckpoint("all_done");

  j.WaitAll(&main_thread, [all_done](std::list<Calc::Result> res) {
    EXPECT_THAT(res, ElementsAre(Field(&Calc::Operand::val, 1 + 2),
                                 Field(&Calc::Operand::val, 3 + 4),
                                 Field(&Calc::Operand::val, 5 + 6)));

    all_done();
  });
  main_thread.RunUntilCheckpoint("all_done");
}

// -----------------------------------------------------------------------------
// Tests for Msg/Reply logic.
// -----------------------------------------------------------------------------

struct MsgReply : public AsyncMessageBase {
  explicit MsgReply(std::string r, PlatformThreadId t)
      : reply(std::move(r)), originator_thread(t) {}
  std::string reply;
  PlatformThreadId originator_thread;
  std::string ToString() {
    return std::to_string(originator_thread) + ":" + reply;
  }
};

struct MsgReq : public AsyncMessageWithReply<MsgReply> {
  explicit MsgReq(std::string r) : request(std::move(r)) {}
  std::string request;
};

struct MsgTerminate : public AsyncMessageBase {};

class SvcTask : public AsyncTask<SvcTask> {
 public:
  using Result = AsyncMessageBase;  // unused
  void On(MsgReq req) {
    req.reply.Send(MsgReply(req.request + " DONE", GetThreadId()));
  }
  void On(MsgTerminate) { Terminate(AsyncMessageBase()); }
};

TEST(AsyncTest, ReqAndReply) {
  base::TestTaskRunner main_thread;
  const PlatformThreadId main_tid = GetThreadId();
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");

  std::atomic<PlatformThreadId> aux_tid{};
  aux_thread.PostTaskAndWaitForTesting([&aux_tid] { aux_tid = GetThreadId(); });

  AsyncHandle<SvcTask> svc = SvcTask::CreateNew(&aux_thread);
  auto reply_received = main_thread.CreateCheckpoint("async_reply");

  svc.SendWithReply(MsgReq("do_stuff"), &main_thread)
      .Then([&](OptionalMsg<MsgReply> r) {
        EXPECT_EQ(GetThreadId(), main_tid);
        ASSERT_TRUE(r.has_value());
        EXPECT_EQ(r->originator_thread, aux_tid);
        EXPECT_EQ(r->reply, "do_stuff DONE");
        reply_received();
      });

  // This is not necessary for the test but catches bug around double-triggering
  // Terminate().
  svc.Send(MsgTerminate());

  main_thread.RunUntilCheckpoint("async_reply");
  main_thread.RunUntilIdle();
}

TEST(AsyncTest, ReplyNullIfTaskTerminatesEarly) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");

  AsyncHandle<SvcTask> svc = SvcTask::CreateNew(&aux_thread);

  svc.Send(MsgTerminate());

  auto reply_received = main_thread.CreateCheckpoint("async_reply");
  svc.SendWithReply(MsgReq("do_stuff"), &main_thread)
      .Then([&](OptionalMsg<MsgReply> r) {
        ASSERT_FALSE(r.has_value());
        reply_received();
      });

  main_thread.RunUntilCheckpoint("async_reply");
}

TEST(AsyncTest, ReplyNullIfTaskDestroyed) {
  base::TestTaskRunner main_thread;
  auto instance = std::make_unique<SvcTask>();
  AsyncHandle<SvcTask> svc =
      SvcTask::AttachToExisting(&main_thread, instance.get());
  instance.reset();
  auto reply_received = main_thread.CreateCheckpoint("async_reply");
  svc.SendWithReply(MsgReq("do_stuff"), &main_thread)
      .Then([&](OptionalMsg<MsgReply> r) {
        ASSERT_FALSE(r.has_value());
        reply_received();
      });

  main_thread.RunUntilCheckpoint("async_reply");
}

TEST(AsyncTest, ReplyJoin) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");
  std::atomic<PlatformThreadId> aux_tid{};
  aux_thread.PostTaskAndWaitForTesting([&aux_tid] { aux_tid = GetThreadId(); });

  AsyncHandle<SvcTask> svc = SvcTask::CreateNew(&aux_thread);

  AsyncJoin<MsgReq::Task> j;
  for (int i = 1; i <= 3; i++) {
    j.Add(svc.SendWithReply(MsgReq(std::to_string(i)), &main_thread));
  }

  auto all_done = main_thread.CreateCheckpoint("all_done");
  std::list<std::string> results;
  j.WaitAll(&main_thread,
            [&results, all_done](std::list<OptionalMsg<MsgReply>> res) {
              for (auto& r : res)
                results.emplace_back(r->ToString());
              all_done();
            });

  main_thread.RunUntilCheckpoint("all_done");
  EXPECT_THAT(results, ElementsAreArray({
                           std::to_string(aux_tid) + ":" + "1 DONE",
                           std::to_string(aux_tid) + ":" + "2 DONE",
                           std::to_string(aux_tid) + ":" + "3 DONE",
                       }));
}

}  // namespace
}  // namespace perfetto::base
