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

#include "perfetto/ext/base/promise.h"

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

TEST(PromiseTest, VoidType) {
  {
    Promise<void> p_rejected;
    std::atomic<bool> rejected;
    p_rejected.GetFuture().Then([&](void* p) {
      ASSERT_EQ(p, nullptr);
      rejected.store(true);
    });
    p_rejected.Reject();
    ASSERT_TRUE(rejected);
  }
  {
    Promise<void> p_resolved;
    std::atomic<bool> resolved;
    p_resolved.GetFuture().Then([&](void* p) {
      ASSERT_NE(p, nullptr);
      resolved.store(true);
    });
    p_resolved.Resolve();
    ASSERT_TRUE(resolved);
  }
}

TEST(PromiseTest, PassMoveOnlyTypesIntoContinuation) {
  Promise<void> p;
  std::unique_ptr<int> ptr(new int(42));
  std::atomic<bool> resolved;
  p.GetFuture().Then([ptr = std::move(ptr), &resolved](void* p) {
    ASSERT_NE(p, nullptr);
    ASSERT_EQ(*ptr, 42);
    resolved.store(true);
  });
  p.Resolve();
  EXPECT_TRUE(resolved.load());
}

TEST(PromiseTest, ResolveAfterThen) {
  base::TestTaskRunner main_thread;
  Promise<int> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.GetFuture().Then([done](int* x) {
    ASSERT_EQ(*x, 42);
    done();
  });
  p.Resolve(42);
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, ResolveBeforeThen) {
  base::TestTaskRunner main_thread;
  Promise<int> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.Resolve(42);
  p.GetFuture().Then([done](int* x) {
    ASSERT_EQ(*x, 42);
    done();
  });
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, RejectAfterThen) {
  base::TestTaskRunner main_thread;
  Promise<int> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.GetFuture().Then([done](int* x) {
    ASSERT_EQ(x, nullptr);
    done();
  });
  p.Reject();
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, RejectBeforeThen) {
  base::TestTaskRunner main_thread;
  Promise<int> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.Reject();
  p.GetFuture().Then([done](int* x) {
    ASSERT_EQ(x, nullptr);
    done();
  });
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, AutoRejectIfOutOfScope) {
  base::TestTaskRunner main_thread;
  auto done = main_thread.CreateCheckpoint("done");
  {
    Promise<int> p;
    p.GetFuture().Then([done](int* x) {
      ASSERT_EQ(x, nullptr);
      done();
    });
  }
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, Chained) {
  Promise<int> p1;
  Promise<std::string> p2;
  auto p2_future = p2.GetFuture();
  p1.GetFuture().Then([p2 = std::move(p2)](int* x) {
    p2.Resolve(std::to_string(*x));  //
  });
  std::atomic<bool> p2_resolved;
  p2_future.Then([&p2_resolved](std::string* s) {
    ASSERT_EQ(*s, "42");
    p2_resolved.store(true);
  });
  p1.Resolve(42);
  ASSERT_TRUE(p2_resolved.load());
}

TEST(PromiseTest, StdMove) {
  base::TestTaskRunner main_thread;
  auto done = main_thread.CreateCheckpoint("done");
  Promise<int> p1;
  p1.GetFuture().Then([](int* x) { ASSERT_EQ(x, nullptr); });
  Promise<int> p2;
  p2.Resolve(42);
  p1 = std::move(p2);
  p1.GetFuture().Then([done](int* x) {
    ASSERT_EQ(*x, 42);
    done();
  });
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, TwoThreads) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");
  Promise<std::string> p;

  auto done = main_thread.CreateCheckpoint("done");
  p.GetFuture().Then([&main_thread, done](std::string* res) {
    EXPECT_EQ(*res, "okay");
    main_thread.PostTask(done);
  });
  aux_thread.PostTaskAndWaitForTesting([&] { p.Resolve(std::string("okay")); });

  main_thread.RunUntilCheckpoint("done");
}

struct C1 {
  explicit C1(std::atomic<int>* dtor_counter) : dtor_counter_(dtor_counter) {}
  ~C1() {
    if (dtor_counter_)
      dtor_counter_->fetch_add(1);
  }

  C1(C1&& o) noexcept {
    dtor_counter_ = o.dtor_counter_;
    o.dtor_counter_ = nullptr;
  }
  C1& operator=(C1&& o) = delete;
  C1(const C1&) = delete;
  C1& operator=(const C1&) = delete;

  std::atomic<int>* dtor_counter_;
};

TEST(PromiseTest, RightDtorCalled) {
  base::TestTaskRunner main_thread;
  Promise<C1> p;
  std::atomic<int> dtor_counter{};
  p.Resolve(C1(&dtor_counter));
  EXPECT_EQ(dtor_counter.load(), 0);

  auto done = main_thread.CreateCheckpoint("done");
  p.GetFuture().Then([done](C1*) { done(); });
  main_thread.RunUntilCheckpoint("done");
  EXPECT_EQ(dtor_counter.load(), 1);
}

TEST(PromiseTest, DtorOnlyOnceWhenMoving) {
  base::TestTaskRunner main_thread;
  std::atomic<int> dtor_counter{};
  Promise<C1> p1;
  Promise<C1> p2;
  p2.Resolve(C1(&dtor_counter));
  p1 = std::move(p2);
  EXPECT_EQ(dtor_counter.load(), 0);

  auto done = main_thread.CreateCheckpoint("done");
  auto f1 = p1.GetFuture();
  auto f2 = std::move(f1);
  f1 = std::move(f2);
  EXPECT_EQ(dtor_counter.load(), 0);

  f1.Then([done](C1*) { done(); });
  main_thread.RunUntilCheckpoint("done");

  EXPECT_EQ(dtor_counter.load(), 1);
}

}  // namespace
}  // namespace perfetto::base
