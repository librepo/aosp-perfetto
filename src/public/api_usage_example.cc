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

#include <inttypes.h>
#include <array>
#include <atomic>
#include <thread>

#include "perfetto/public/data_source.h"
#include "perfetto/public/platform.h"
#include "perfetto/public/tracing.h"
#include "perfetto/trace/trace_packet.pbzero.h"

// TODO: this is wrong, embedders shouldn't have this dependency.
// Or maybe we should promote DSD to the /public/ layer?
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/trace_config.h"

// Not really necessary, just used here to print out something easily.
#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"

namespace {

class MyDataSource : public perfetto::DataSource<MyDataSource> {
 public:
  void OnStart(StartArgs) override {
    PERFETTO_ILOG("DS start");
    my_custom_state = (-1 * my_custom_state) + 1;
  }

  void OnStop(StopArgs) override {
    PERFETTO_ILOG("DS stop");
    my_custom_state *= -1;
  }

  int my_custom_state = 0;
};

}  // namespace

DEFINE_DATA_SOURCE_STATIC_MEMBERS(MyDataSource);

int main(int argc, char** argv) {
  bool use_system = argc > 1 && !strcmp(argv[1], "system");

  perfetto::TracingInitArgs args;
  args.backends =
      use_system ? perfetto::kSystemBackend : perfetto::kInProcessBackend;
  args.platform = perfetto::Platform::GetDefaultPlatform();
  perfetto::Tracing::Initialize(args);

  perfetto::DataSourceDescriptor dsd;
  dsd.set_name("my_data_source");
  MyDataSource::Register(dsd);

  // If we are using the in-process mode, start the trace internally.
  std::unique_ptr<perfetto::TracingSession> tracing_session;
  if (args.backends == perfetto::kInProcessBackend) {
    perfetto::TraceConfig cfg;
    cfg.set_duration_ms(5000);
    cfg.add_buffers()->set_size_kb(1024);
    auto* ds_cfg = cfg.add_data_sources();
    ds_cfg->mutable_config()->set_name("my_data_source");

    perfetto::TracingSessionArgs trace_args;
    trace_args.trace_config = &cfg;
    tracing_session = perfetto::Tracing::CreateSession(trace_args);
    tracing_session->Start();
  }

#if 0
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
#else
  auto worker_main = [](int thread_num) {
    for (int i = 0; i < 10; i++) {
      PERFETTO_LOG("[thread %d] Tick", thread_num);

      MyDataSource::Trace([thread_num](MyDataSource::TraceArgs trace_args) {
        PERFETTO_LOG("[thread %d] Trace lambda called", thread_num);
        static uint64_t n = 0;
        trace_args.NewTracePacket()->set_timestamp(++n);

        // This takes a lock that guarantees absence of concurrent desturction.
        auto handle = trace_args.GetDataSourceLocked();
        PERFETTO_LOG("run: %d", handle->my_custom_state);
      });
      sleep(1);
    }
  };

  std::thread t1(worker_main, 1);
  std::thread t2(worker_main, 2);

  t1.join();
  t2.join();
  sleep(1);
#endif
  PERFETTO_ILOG("Quitting");
}
