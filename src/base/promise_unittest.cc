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

struct TestRes : public PromiseResult {
  explicit TestRes(int v) : val(v) {}
  int val;
};

TEST(PromiseTest, ResolveAfterThen) {
  base::TestTaskRunner main_thread;
  Promise<TestRes> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.GetFuture().Then([done](TestRes* x) {
    ASSERT_EQ(x->val, 42);
    done();
  });
  p.Resolve(std::make_unique<TestRes>(42));
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, ResolveBeforeThen) {
  base::TestTaskRunner main_thread;
  Promise<TestRes> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.Resolve(std::make_unique<TestRes>(42));
  p.GetFuture().Then([done](TestRes* x) {
    ASSERT_EQ(x->val, 42);
    done();
  });
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, RejectAfterThen) {
  base::TestTaskRunner main_thread;
  Promise<TestRes> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.GetFuture().Then([done](TestRes* x) {
    ASSERT_EQ(x, nullptr);
    done();
  });
  p.Reject();
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, RejectBeforeThen) {
  base::TestTaskRunner main_thread;
  Promise<TestRes> p;
  auto done = main_thread.CreateCheckpoint("done");
  p.Reject();
  p.GetFuture().Then([done](TestRes* x) {
    ASSERT_EQ(x, nullptr);
    done();
  });
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, AutoRejectIfOutOfScope) {
  base::TestTaskRunner main_thread;
  auto done = main_thread.CreateCheckpoint("done");
  {
    Promise<TestRes> p;
    p.GetFuture().Then([done](TestRes* x) {
      ASSERT_EQ(x, nullptr);
      done();
    });
  }
  main_thread.RunUntilCheckpoint("done");
}

TEST(PromiseTest, StdMove) {
  base::TestTaskRunner main_thread;
  auto done = main_thread.CreateCheckpoint("done");
  Promise<TestRes> p1;
  p1.GetFuture().Then([](TestRes* x) { ASSERT_EQ(x, nullptr); });
  Promise<TestRes> p2;
  p2.Resolve(std::make_unique<TestRes>(42));
  p1 = std::move(p2);
  p1.GetFuture().Then([done](TestRes* x) {
    ASSERT_EQ(x->val, 42);
    done();
  });
  main_thread.RunUntilCheckpoint("done");
}


// TODO test form other threads.

}  // namespace
}  // namespace perfetto::base
