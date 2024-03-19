/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "src/tracing/service/async.h"

#include "perfetto/ext/base/thread_task_runner.h"
#include "test/gtest_and_gmock.h"

namespace perfetto {
namespace {

struct Msg1 : public AsyncMessageBase {};
struct Msg2 : public AsyncMessageBase {};

class Task1 : public AsyncTask<Task1> {
public:
 struct Resultz : public AsyncMessageBase {
  explicit Resultz(int v) : val(v) {}
  int val;
 };
 using Result = Resultz;

 void On(Msg1){
  // Terminate(Msg1{});
  Terminate(Resultz{42});
 }

 void On(Msg2) {

 }

};

class Task2 : public AsyncTask<Task2> {
public:
 struct Result : public AsyncMessageBase {};

 void On(Task1::Resultz res) {
  PERFETTO_LOG("Task2::On(T1Res) = %d", res.val);
 }

};


TEST(AsyncTest, Test) {
  auto ttr = base::ThreadTaskRunner::CreateAndStart("ttr1");
  AsyncHandle<Task1> t1 = NewAsyncTask<Task1>(&ttr);
  AsyncHandle<Task2> t2 = NewAsyncTask<Task2>(&ttr);
  t1.Send(Msg1{});
  t1.Await(t2);
  // t1.Await(t2);
}

}  // namespace
}  // namespace perfetto
