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

#include <thread>

#include "perfetto/public/tracing.h"

// TODO: embedders shouldn't have this dependency.
// We should should probably promote DSD to the /public/ layer?
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/trace_config.h"

// Not really necessary, just used here to measure timing.
#include "perfetto/base/time.h"

namespace {

class MyDataSource : public perfetto::DataSource<MyDataSource> {
 public:
  void OnStart(StartArgs) override {
    printf("OnStart!\n");
    my_custom_state = (-1 * my_custom_state) + 1;
  }

  void OnStop(StopArgs) override {
    printf("OnStop!\n");
    my_custom_state *= -1;
  }

  int my_custom_state = 0;
};

}  // namespace

DEFINE_DATA_SOURCE_STATIC_MEMBERS(MyDataSource);

static std::shared_ptr<perfetto::TracingSession> StartTracingInProcess();

int main(int argc, char** argv) {
  // This example can work both in "system mode" (connect to traced) and
  // in-process mode (bring up in-process daemon).
  bool use_system = argc > 1 && !strcmp(argv[1], "system");

  // Initialize tracing.
  perfetto::TracingInitArgs args;
  args.backends =
      use_system ? perfetto::kSystemBackend : perfetto::kInProcessBackend;
  args.platform = perfetto::Platform::GetDefaultPlatform();
  perfetto::Tracing::Initialize(args);

  // Register the custom data source.
  perfetto::DataSourceDescriptor dsd;
  dsd.set_name("my_data_source");
  MyDataSource::Register(dsd);

  // If we are using the in-process mode, start the trace internally.
  std::shared_ptr<perfetto::TracingSession> tracing_session;
  if (args.backends == perfetto::kInProcessBackend)
    tracing_session = StartTracingInProcess();

  // Emit some events and measure the tracing time.
  sleep(1);
  static constexpr int NREP = 10000000;
  auto tstart = perfetto::base::GetWallTimeNs();
  for (int rep = 0; rep < NREP; rep++) {
    MyDataSource::Trace([](MyDataSource::TraceArgs trace_args) {
      static uint64_t n = 0;
      trace_args.NewTracePacket()->set_timestamp(++n);
    });
  }
  auto tend = perfetto::base::GetWallTimeNs();
  printf("T per event. %.3f ns", (tend - tstart).count() / 1.0 / NREP);

  // A sllightly more complicated example with several threads.
  auto worker_main = [](int thread_num) {
    for (int i = 0; i < 10; i++) {
      printf("[thread %d] Tick\n", thread_num);

      MyDataSource::Trace([thread_num](MyDataSource::TraceArgs trace_args) {
        printf("[thread %d] Trace lambda called\n", thread_num);
        static uint64_t n = 0;
        trace_args.NewTracePacket()->set_timestamp(++n);

        // This takes a lock that guarantees absence of concurrent desturction.
        auto handle = trace_args.GetDataSourceLocked();
        printf("run: %d\n", handle->my_custom_state);
      });
      sleep(1);
    }
  };

  std::thread t1(worker_main, 1);
  std::thread t2(worker_main, 2);

  t1.join();
  t2.join();
  sleep(1);

  printf("\nDone. Quitting\n");
}

static std::shared_ptr<perfetto::TracingSession> StartTracingInProcess() {
  std::shared_ptr<perfetto::TracingSession> tracing_session;

  // Prepare the trace config.
  perfetto::TraceConfig cfg;
  cfg.set_duration_ms(5000);
  cfg.add_buffers()->set_size_kb(1024);
  auto* ds_cfg = cfg.add_data_sources();
  ds_cfg->mutable_config()->set_name("my_data_source");

  // Start the session.
  tracing_session =
      perfetto::Tracing::NewTrace(perfetto::BackendType::kInProcessBackend);

  tracing_session->Setup(cfg);
  tracing_session->SetOnStopCallback([tracing_session] {
    printf("Stop Compelte, starting readback!\n");
    tracing_session->ReadTrace(
        [](perfetto::TracingSession::ReadTraceCallbackArgs cb_args) {
          printf("On data, got %zu bytes, eof=%d!\n", cb_args.size,
                 !cb_args.has_more);
        });
  });
  tracing_session->Start();
  return tracing_session;
}
