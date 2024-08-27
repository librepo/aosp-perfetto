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
#include <optional>
#include <vector>

#include "perfetto/base/thread_utils.h"
#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "src/base/test/test_task_runner.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::base {
namespace {

using ::testing::ElementsAre;
using ::testing::ElementsAreArray;
using ::testing::Eq;
using ::testing::Field;
using ::testing::Pointee;

TEST(PromiseTest, VoidType) {
  {
    Promise<void> p_rejected;
    std::optional<bool> resolved;
    p_rejected.GetFuture().Then([&resolved](bool r) { resolved.emplace(r); });
    p_rejected.Reject();
    ASSERT_EQ(resolved, false);
  }
  {
    Promise<void> p_resolved;
    std::optional<bool> resolved;
    p_resolved.GetFuture().Then([&resolved](bool r) { resolved.emplace(r); });
    p_resolved.Resolve();
    ASSERT_EQ(resolved, true);
  }
}
TEST(PromiseTest, PassMoveOnlyTypesIntoContinuation) {
  Promise<void> p;
  std::unique_ptr<int> ptr(new int(42));
  std::optional<bool> resolved;
  p.GetFuture().Then([ptr = std::move(ptr), &resolved](bool r) {
    resolved.emplace(r);
    ASSERT_EQ(*ptr, 42);
  });
  p.Resolve();
  EXPECT_EQ(resolved, true);
}

TEST(PromiseTest, ResolveAfterThen) {
  Promise<int> p;
  std::optional<int> result;
  p.GetFuture().Then([&result](std::unique_ptr<int> x) {
    ASSERT_TRUE(x);
    result.emplace(*x);
  });
  p.Resolve(42);
  ASSERT_EQ(result, 42);
}

TEST(PromiseTest, ResolveBeforeThen) {
  Promise<int> p;
  std::optional<int> result;
  p.Resolve(42);
  p.GetFuture().Then([&result](std::unique_ptr<int> x) {
    ASSERT_TRUE(x);
    result.emplace(*x);
  });
  ASSERT_EQ(result, 42);
}

TEST(PromiseTest, RejectAfterThen) {
  Promise<int> p;
  bool rejected = false;
  p.GetFuture().Then(
      [&rejected](std::unique_ptr<int> x) { rejected = x.get() == nullptr; });
  p.Reject();
  ASSERT_TRUE(rejected);
}

TEST(PromiseTest, RejectBeforeThen) {
  Promise<int> p;
  p.Reject();
  bool rejected = false;
  p.GetFuture().Then(
      [&rejected](std::unique_ptr<int> x) { rejected = x.get() == nullptr; });
  ASSERT_TRUE(rejected);
}

TEST(PromiseTest, AutoRejectIfOutOfScope) {
  bool rejected = false;
  {
    Promise<int> p;
    p.GetFuture().Then([&rejected](std::unique_ptr<int> x) {
      rejected = x.get() == nullptr;  //
    });
  }
  ASSERT_TRUE(rejected);
}

TEST(PromiseTest, Chained) {
  Promise<int> p1;
  Promise<std::string> p2;
  auto p2_future = p2.GetFuture();
  p1.GetFuture().Then([p2 = std::move(p2)](std::unique_ptr<int> x) {
    ASSERT_TRUE(x);
    p2.Resolve(std::to_string(*x));  //
  });
  std::string p2_result;
  p2_future.Then([&p2_result](std::unique_ptr<std::string> s) {
    ASSERT_TRUE(s);
    p2_result = *s;
  });
  p1.Resolve(42);
  ASSERT_EQ(p2_result, "42");
}

TEST(PromiseTest, StdMove) {
  Promise<int> p1;
  bool p1_rejected = false;
  p1.GetFuture().Then([&p1_rejected](std::unique_ptr<int> x) {
    ASSERT_EQ(x.get(), nullptr);
    p1_rejected = true;
  });
  Promise<int> p2;
  p2.Resolve(42);
  p1 = std::move(p2);
  ASSERT_TRUE(p1_rejected);
  std::optional<int> result;
  p1.GetFuture().Then([&result](std::unique_ptr<int> x) {
    ASSERT_TRUE(x);
    result.emplace(*x);
  });
  ASSERT_EQ(result, 42);
}

TEST(PromiseTest, TwoThreads) {
  base::TestTaskRunner main_thread;
  auto aux_thread = base::ThreadTaskRunner::CreateAndStart("aux_thread");
  Promise<std::string> p;

  auto done = main_thread.CreateCheckpoint("done");
  p.GetFuture().Then([&main_thread, done](std::unique_ptr<std::string> res) {
    ASSERT_TRUE(res);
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
  p.GetFuture().Then([done](std::unique_ptr<C1>) { done(); });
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

  f1.Then([done](std::unique_ptr<C1>) { done(); });
  main_thread.RunUntilCheckpoint("done");

  EXPECT_EQ(dtor_counter.load(), 1);
}

TEST(PromiseTest, PromiseJoin) {
  std::list<Promise<int>> promises;
  std::list<Future<int>> futures;

  for (int i = 1; i <= 3; i++) {
    promises.emplace_back();
    futures.emplace_back(promises.back().GetFuture());
  }

  auto joined = PromiseJoin(std::move(futures));

  std::list<std::unique_ptr<int>> results;
  joined.Then([&results](std::unique_ptr<std::list<std::unique_ptr<int>>> r) {
    ASSERT_TRUE(r);
    results = std::move(*r);
  });

  promises.front().Resolve(1);
  promises.pop_front();

  promises.front().Reject();
  promises.pop_front();

  promises.front().Resolve(3);
  promises.pop_front();

  EXPECT_THAT(results, ElementsAre(Pointee(1), Eq(nullptr), Pointee(3)));
}

TEST(PromiseTest, PromiseJoin_ResolveBeforeJoin) {
  std::list<Promise<int>> promises;
  std::list<Future<int>> futures;

  for (int i = 1; i <= 3; i++) {
    promises.emplace_back();
    futures.emplace_back(promises.back().GetFuture());
  }

  auto joined = PromiseJoin(std::move(futures));

  promises.front().Resolve(1);
  promises.pop_front();

  promises.front().Reject();
  promises.pop_front();

  promises.front().Resolve(3);
  promises.pop_front();

  std::list<std::unique_ptr<int>> results;
  joined.Then([&results](std::unique_ptr<std::list<std::unique_ptr<int>>> r) {
    ASSERT_TRUE(r);
    results = std::move(*r);
  });

  EXPECT_THAT(results, ElementsAre(Pointee(1), Eq(nullptr), Pointee(3)));
}

TEST(PromiseTest, PromiseJoin_ResolveAfterOne) {
  std::list<Promise<int>> promises;
  std::list<Future<int>> futures;

  for (int i = 1; i <= 3; i++) {
    promises.emplace_back();
    futures.emplace_back(promises.back().GetFuture());
  }

  auto joined = PromiseJoin(std::move(futures));

  promises.front().Resolve(1);
  promises.pop_front();

  std::list<std::unique_ptr<int>> results;
  joined.Then([&results](std::unique_ptr<std::list<std::unique_ptr<int>>> r) {
    ASSERT_TRUE(r);
    results = std::move(*r);
  });

  promises.front().Reject();
  promises.pop_front();

  promises.front().Resolve(3);
  promises.pop_front();

  EXPECT_THAT(results, ElementsAre(Pointee(1), Eq(nullptr), Pointee(3)));
}

}  // namespace
}  // namespace perfetto::base
