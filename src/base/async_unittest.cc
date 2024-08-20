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

#include <functional>

#include "perfetto/ext/base/thread_checker.h"
#include "perfetto/ext/base/thread_task_runner.h"
#include "src/base/test/test_task_runner.h"
#include "test/gtest_and_gmock.h"

namespace perfetto::base {
namespace {

using ::testing::ElementsAreArray;
using ::testing::Field;

class TestSvc : public AsyncTask<TestSvc> {
 public:
  void Increment(int x) {
    PERFETTO_DCHECK_THREAD(thread_checker);
    value_ += x;
  }

  void AssertEq(int exp) {
    PERFETTO_DCHECK_THREAD(thread_checker);
    ASSERT_EQ(value_, exp);
  }

  void CallToString(std::function<void(std::string)> fn) {
    PERFETTO_DCHECK_THREAD(thread_checker);
    fn(std::to_string(value_));
  }

  void Crash() PERFETTO_NORETURN { PERFETTO_FATAL("this should never be hit"); }

  int value_ = 0;
  base::ThreadChecker thread_checker;
};

TEST(AsyncTest, Svc) {
  base::TestTaskRunner main_thread;
  auto svc_thread = base::ThreadTaskRunner::CreateAndStart("svc_thread");
  std::unique_ptr<TestSvc> svc;
  std::atomic<PlatformThreadId> svc_tid{};
  std::atomic<bool> to_string_called{};

  // Create the service on a dedicated thread.
  svc_thread.PostTaskAndWaitForTesting([&] {
    svc_tid = GetThreadId();
    svc = std::make_unique<TestSvc>();
  });

  AsyncHandle<TestSvc> h = TestSvc::AttachInstance(&svc_thread, svc.get());

  // Using Option 1.
  h.Invoke(&TestSvc::Increment, 1);
  h.Invoke(&TestSvc::AssertEq, 1);
  h.Invoke(&TestSvc::Increment, 3);
  h.Invoke(&TestSvc::AssertEq, 4);

  h.Invoke(&TestSvc::CallToString,
           std::function<void(std::string)>([&](std::string res) {
             EXPECT_EQ(res, "4");
             EXPECT_EQ(GetThreadId(), svc_tid);
             to_string_called = true;
           }));

  // Using Option 2
  h.PostTask([h] {
    h.get()->Increment(-1);
    h.get()->Increment(1);
    h.get()->AssertEq(4);
  });

  // Using Option 3
  h.PostTask([](TestSvc* svc) {
    svc->Increment(-1);
    svc->Increment(1);
    svc->AssertEq(4);
  });

  svc_thread.PostTaskAndWaitForTesting([&] { svc.reset(); });

  // Test that invoking methods on the handle after the object has been
  // destroyed turns them into no-ops.
  h.Invoke(&TestSvc::Crash);  // Option 1
  h.PostTask([h] { h.get()->Crash(); });  // Option 2
  h.PostTask([](TestSvc* svc) { svc->Crash(); });  // Option 3

  // Linearize main_thread with the service thread, so everything that could
  // have caused a crash gets a chance to run.
  auto done = main_thread.CreateCheckpoint("done");
  svc_thread.PostTaskAndWaitForTesting([&] { main_thread.PostTask(done); });
  main_thread.RunUntilCheckpoint("done");
  EXPECT_TRUE(to_string_called);
}

}  // namespace
}  // namespace perfetto::base
