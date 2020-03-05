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

#include "perfetto/ext/base/thread_task_runner.h"

#include <thread>

#include "perfetto/ext/base/thread_checker.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace base {
namespace {

class ThreadTaskRunnerTest : public ::testing::Test {};

struct Foo {
  ~Foo() { PERFETTO_ELOG("~Foo()"); }

  int x = 32;
  int y = 64;
};

TEST_F(ThreadTaskRunnerTest, Sanity) {
  std::unique_ptr<Foo> p = std::unique_ptr<Foo>{new Foo{}};
  Foo* local_p = p.get();
  if (local_p) {
  }  // shut the compiler up

  ThreadTaskRunnerWithState<Foo> task_runner =
      ThreadTaskRunnerWithState<Foo>::CreateAndStart(std::move(p));

  // TODO: usually, we want Foo to hold a pointer to its task runner (s.t. this
  // thread could do local_p->PostStructuredTask()), which this doesn't achieve
  // as the object is constructed prior to TTR existing.
}

}  // namespace
}  // namespace base
}  // namespace perfetto
