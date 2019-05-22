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

#include "perfetto/trace/gpu/gpu_stats.pbzero.h"

// TODO: embedders shouldn't have this dependency.
// We should should probably promote DSD to the /public/ layer?
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/trace_config.h"

// Not really necessary, just used here to measure timing.
#include "perfetto/base/time.h"

namespace {

class MyDataSource : public perfetto::DataSource<MyDataSource> {
 public:
  void OnStart(const StartArgs&) override {
    printf("OnStart!\n");
    my_custom_state = (-1 * my_custom_state) + 1;
  }

  void OnStop(const StopArgs&) override {
    printf("OnStop!\n");
    my_custom_state *= -1;
  }

  int my_custom_state = 0;
  int64_t counter = 0;
};

}  // namespace

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(MyDataSource);

static std::shared_ptr<perfetto::TracingSession> StartTracingInProcess();

int main(int argc, char** argv) {
  // Initialize tracing.
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kSystemBackend;
  args.platform = perfetto::Platform::GetDefaultPlatform();
  perfetto::Tracing::Initialize(args);

  // Register the custom data source.
  perfetto::DataSourceDescriptor dsd;
  dsd.set_name("my_data_source");
  MyDataSource::Register(dsd);

  std::shared_ptr<perfetto::TracingSession> tracing_session;

  // Emit some events and measure the tracing time.
  sleep(1);
  static constexpr int NREP = 10000000;
  auto tstart = perfetto::base::GetWallTimeNs();
  for (int rep = 0; rep < NREP; rep++) {
    MyDataSource::Trace([](MyDataSource::TraceContext ctx) {
      static uint64_t n = 0;
      ctx.NewTracePacket()->set_timestamp(++n);
    });
  }
  auto tend = perfetto::base::GetWallTimeNs();
  printf("T per event. %.3f ns", (tend - tstart).count() / 1.0 / NREP);

  // A sllightly more complicated example with several threads.
  while(true) {

    MyDataSource::Trace([](MyDataSource::TraceContext ctx) {
        printf("Trace lambda called\n");

        // This takes a lock that guarantees absence of concurrent desturction.
        auto handle = ctx.GetDataSourceLocked();
        printf("run: %d\n", handle->my_custom_state);

        auto packet = ctx.NewTracePacket();
        packet->set_timestamp(static_cast<uint64_t>(perfetto::base::GetBootTimeNs().count()));
        auto* gpu_stats = packet->set_gpu_stats();
        auto* counters = gpu_stats->add_counters();
        counters->set_counter_id(0);
        counters->set_value(handle->counter);
        ++(handle->counter);
    });
    sleep(1);
  }

}
