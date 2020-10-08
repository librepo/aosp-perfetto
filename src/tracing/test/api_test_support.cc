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

#include "src/tracing/test/api_test_support.h"

#include "perfetto/base/proc_utils.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/temp_file.h"
#include "src/tracing/internal/tracing_muxer_impl.h"
#include "test/test_helper.h"

#include <sstream>

namespace perfetto {
namespace test {
namespace {

class InProcessSystemService {
 public:
  InProcessSystemService() : socket_dir_(perfetto::base::TempDir::Create()) {
    std::stringstream producer_path;
    producer_path << socket_dir_.path() << "/traced_producer";
    producer_path_ = producer_path.str();
    setenv("PERFETTO_PRODUCER_SOCK_NAME", producer_path_.c_str(),
           /*overwrite=*/true);

    std::stringstream consumer_path;
    consumer_path << socket_dir_.path() << "/traced_consumer";
    consumer_path_ = consumer_path.str();
    printf("SETENV %s\n", consumer_path_.c_str());
    setenv("PERFETTO_CONSUMER_SOCK_NAME", consumer_path_.c_str(),
           /*overwrite=*/true);

    service_thread_.reset(new perfetto::ServiceThread(
        producer_path.str().c_str(), consumer_path_.c_str()));
    service_thread_->Start();
  }

  ~InProcessSystemService() {
    service_thread_.reset();
    unlink(producer_path_.c_str());
    unlink(consumer_path_.c_str());
  }

 private:
  perfetto::base::TempDir socket_dir_;
  std::string producer_path_;
  std::string consumer_path_;
  std::unique_ptr<perfetto::ServiceThread> service_thread_;
};

InProcessSystemService* g_system_service;
perfetto::base::TestTaskRunner* g_test_task_runner;
perfetto::TestHelper* g_test_helper;

}  // namespace

int32_t GetCurrentProcessId() {
  return static_cast<int32_t>(base::GetProcessId());
}

void StartSystemService() {
  if (getpid()) {
    // if (g_test_helper)
    // return;
    g_test_task_runner = new perfetto::base::TestTaskRunner();
    auto old = g_test_helper;
    g_test_helper = new perfetto::TestHelper(g_test_task_runner);
    g_test_helper->StartServiceIfRequired();
    delete old;
    return;
  }
  if (g_system_service)
    return;
  g_system_service = new InProcessSystemService();
  // Clean up the temporary socket directory at exit.
  atexit([] {
    delete g_system_service;
    g_system_service = nullptr;
  });
}

void StopSystemService() {
  // delete g_test_helper;
  // g_test_helper = nullptr;
}

void SyncProducers() {
  auto* muxer = reinterpret_cast<perfetto::internal::TracingMuxerImpl*>(
      perfetto::internal::TracingMuxer::Get());
  muxer->SyncProducersForTesting();
}

}  // namespace test
}  // namespace perfetto
