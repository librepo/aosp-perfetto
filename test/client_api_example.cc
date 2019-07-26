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

#include "perfetto/tracing.h"

#include <functional>
#include <string>
#include <thread>

#include "perfetto/ext/base/time.h"
#include "perfetto/trace/interned_data/interned_data.pbzero.h"
#include "perfetto/trace/test_event.pbzero.h"
#include "perfetto/trace/trace_packet.pbzero.h"
#include "perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "perfetto/trace/track_event/track_event.pbzero.h"

// Deliberately not pulling any non-public perfetto header to spot accidental
// header public -> non-public dependency while building this file.

namespace {

class MyDataSource : public perfetto::DataSource<MyDataSource> {
 public:
  void OnSetup(const SetupArgs& args) override {
    // This can be used to access the domain-specific DataSourceConfig, via
    // args.config->xxx_config_raw().
    PERFETTO_ILOG("OnSetup called, name: %s", args.config->name().c_str());
  }

  void OnStart(const StartArgs&) override { PERFETTO_ILOG("OnStart called"); }

  void OnStop(const StopArgs&) override { PERFETTO_ILOG("OnStop called"); }
};

void AddEvent(const std::string& name, bool begin) {
  MyDataSource::Trace([&name, begin](MyDataSource::TraceContext ctx) {
    uint64_t name_id = std::hash<std::string>{}(name);
    auto packet = ctx.NewTracePacket();
    auto* te = packet->set_track_event();
    te->set_timestamp_absolute_us(perfetto::base::GetWallTimeNs().count() /
                                  1000);
    auto* le = te->set_legacy_event();
    le->set_phase(begin ? 'B' : 'E');
    if (begin) {
      le->set_name_iid(name_id);

      auto* id = packet->set_interned_data();
      auto* ename = id->add_legacy_event_names();
      ename->set_iid(name_id);
      ename->set_name(name.c_str());
    }
  });
}
}  // namespace

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(MyDataSource);

int main() {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kSystemBackend;
  perfetto::Tracing::Initialize(args);

  // DataSourceDescriptor can be used to advertise domain-specific features.
  perfetto::DataSourceDescriptor dsd;
  dsd.set_name("com.example.mytrace");
  MyDataSource::Register(dsd);

  sleep(1);

  MyDataSource::Trace([](MyDataSource::TraceContext ctx) {
    PERFETTO_LOG("Creating thread descriptor");
    auto packet = ctx.NewTracePacket();
    packet->set_incremental_state_cleared(1);
    packet->set_timestamp(
        static_cast<uint64_t>(perfetto::base::GetWallTimeNs().count()));
    auto* td = packet->set_thread_descriptor();
    td->set_pid(100);
    td->set_tid(100);
    td->set_thread_name("thread name");
  });

  for (int p = 0;; p++) {
    sleep(1);
    AddEvent("Root " + std::to_string(p), true);
    usleep(10000);

    AddEvent("nested1", true);
    usleep(10000);
      AddEvent("nested2", true);
      usleep(1000);
      AddEvent("nested2", false);
    usleep(10000);
    AddEvent("nested1", false);
    usleep(20000);

    AddEvent("root", false);
  }
}
