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
#include <stdint.h>

#include <array>
#include <atomic>
#include <thread>

#include "perfetto/public/data_source.h"
#include "perfetto/public/tracing.h"
#include "perfetto/trace/trace_packet.pbzero.h"

// TODO: this is wrong, embedders shouldn't have this dependency.
// Or maybe we should promote DSD to the /public/ layer?
#include "perfetto/tracing/core/data_source_descriptor.h"

// using namespace perfetto;

#include "perfetto/base/logging.h"
#include "perfetto/base/time.h"

namespace {

class MyDataSource : public perfetto::DataSource<MyDataSource> {
  // static void GetDescriptor(perfetto::DataSourceDescriptor* desc);

  void OnSetup(const perfetto::DataSourceConfig&) override {}
  void OnStart() override { PERFETTO_ILOG("DS start"); }
  void OnStop() override { PERFETTO_ILOG("DS stop"); }
};

}  // namespace

// TODO: this needs to be hidden behind a macro, like
// INSTANTIATE_DATA_SOURCE(MyDataSource).
template <>
perfetto::internal::DataSourceStaticState
    perfetto::DataSource<MyDataSource>::static_state_{};

template <>
thread_local perfetto::internal::DataSourceThreadLocalState*
    perfetto::DataSource<MyDataSource>::tls_state_ = nullptr;

int main() {
  using TPacket = perfetto::protos::pbzero::TracePacket;

  perfetto::TracingInitArgs args;
  args.backends = perfetto::TracingInitArgs::Backends::kSystem;
  perfetto::Tracing::Initialize(args);

  perfetto::DataSourceDescriptor dsd;
  dsd.set_name("my_data_source");
  // perfetto::Context::Get()->RegisterDataSource<MyDataSource>(dsd);

#if 1
  sleep(1);
  static constexpr int NREP = 10000000;
  auto tstart = perfetto::base::GetWallTimeNs();
  for (int rep = 0; rep < NREP; rep++) {
    MyDataSource::Trace<TPacket>([](MyDataSource::TraceArgs<TPacket> arg) {
      static uint64_t n = 0;
      arg.packet->set_timestamp(++n);
    });
  }
  auto tend = perfetto::base::GetWallTimeNs();
  printf("T per event. %.3f ns", (tend - tstart).count() / 1.0 / NREP);
#else
  auto worker_main = [] {
    for (int i = 0; i < 10; i++) {
      PERFETTO_LOG("Tick");

      MyDataSource::Trace<TPacket>([](MyDataSource::TraceArgs<TPacket> arg) {
        PERFETTO_LOG("  Trace lambda called!");
        static uint64_t n = 0;
        arg.packet->set_timestamp(++n);
      });
      sleep(1);
    }
  };

  std::thread t1(worker_main);
  std::thread t2(worker_main);

  t1.join();
  t2.join();
  sleep(1);
#endif
  PERFETTO_ILOG("Quitting");
}
