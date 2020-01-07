/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include <jni.h>

#include "perfetto/ext/traced/traced.h"
#include "perfetto/ext/tracing/ipc/default_socket.h"

#include "src/base/test/test_task_runner.h"

#include "test/fake_producer.h"

namespace {

std::mutex g_mutex;

// These variables are guarded by the above mutex.
static std::function<void()>* g_activity_cp = nullptr;
static std::function<void()>* g_service_cp = nullptr;
static std::function<void()>* g_isolated_service_cp = nullptr;

}  // namespace

namespace perfetto {
namespace {

void ListenAndRespond(const std::string& name, std::function<void()>** cp) {
  {
    // Ensure that we don't create multiple instances of the same producer.
    // If the passed checkpoint is non-null, that means it's still running
    // so we don't need to create another instance.
    std::lock_guard<std::mutex> guard(g_mutex);
    if (*cp)
      return;
  }

  base::TestTaskRunner task_runner;
  FakeProducer producer(name);
  producer.Connect(GetProducerSocket(), &task_runner, [] {}, [] {});

  // Setup a callback which exectes the above checkpoint when it is
  // called. Note that we need to execute the checkpoint on the task-runner
  // thread so we have to post it back to the task runner thread itself.
  auto checkpoint = task_runner.CreateCheckpoint("checkpoint.quit");
  std::function<void()> cp_exec = [&task_runner, &checkpoint]() {
    task_runner.PostTask(checkpoint);
  };
  {
    std::lock_guard<std::mutex> guard(g_mutex);
    *cp = &cp_exec;
  }

  // Place an unreasonably long timeout of 30 minutes. The test runner should
  // ensure that the test should be ended well before we hit this timeout.
  task_runner.RunUntilCheckpoint("checkpoint.quit", 30 * 60 * 1000);

  // Ensure that the checkpoint can't be run again so don't accidentally
  // access out of bounds memory.
  {
    std::lock_guard<std::mutex> guard(g_mutex);
    *cp = nullptr;
  }
}

}  // namespace
}  // namespace perfetto

extern "C" JNIEXPORT void JNICALL
Java_android_perfetto_producer_ProducerActivity_killTaskRunner(JNIEnv*,
                                                               jclass) {
  std::lock_guard<std::mutex> guard(g_mutex);
  if (g_activity_cp) {
    (*g_activity_cp)();
  }
}

extern "C" JNIEXPORT void JNICALL
Java_android_perfetto_producer_ProducerIsolatedService_killTaskRunner(JNIEnv*,
                                                                      jclass) {
  std::lock_guard<std::mutex> guard(g_mutex);
  if (g_service_cp) {
    (*g_service_cp)();
  }
}

extern "C" JNIEXPORT void JNICALL
Java_android_perfetto_producer_ProducerService_killTaskRunner(JNIEnv*, jclass) {
  std::lock_guard<std::mutex> guard(g_mutex);
  if (g_isolated_service_cp) {
    (*g_isolated_service_cp)();
  }
}

extern "C" JNIEXPORT void JNICALL
Java_android_perfetto_producer_ProducerActivity_setupProducer(JNIEnv*, jclass) {
  perfetto::ListenAndRespond("android.perfetto.cts.ProducerActivity",
                             &g_activity_cp);
}

extern "C" JNIEXPORT void JNICALL
Java_android_perfetto_producer_ProducerIsolatedService_setupProducer(JNIEnv*,
                                                                     jclass) {
  perfetto::ListenAndRespond("android.perfetto.cts.ProducerIsolatedService",
                             &g_isolated_service_cp);
}

extern "C" JNIEXPORT void JNICALL
Java_android_perfetto_producer_ProducerService_setupProducer(JNIEnv*, jclass) {
  perfetto::ListenAndRespond("android.perfetto.cts.ProducerService",
                             &g_service_cp);
}
