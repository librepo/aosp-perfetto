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

#include <chrono>
#include <condition_variable>
#include <functional>
#include <list>
#include <mutex>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "perfetto/public/tracing.h"
#include "perfetto/trace/test_event.pbzero.h"
#include "perfetto/trace/trace.pb.h"
#include "perfetto/trace/trace_packet.pbzero.h"

// Deliberately not pulling any non-public perfetto header to spot accidental
// header public -> non-public dependency while building this file.

// TODO(primiano): move these generated classes to /public/.
#include "perfetto/tracing/core/data_source_descriptor.h"
#include "perfetto/tracing/core/trace_config.h"

namespace {

using ::testing::_;
using ::testing::StrEq;
using ::testing::Property;
using ::testing::NiceMock;
using ::testing::Invoke;
using ::testing::InvokeWithoutArgs;

static constexpr auto kTimeout = std::chrono::seconds(5);

struct WaitableEvent {
  std::mutex mutex_;
  std::condition_variable cv_;
  bool notified_ = false;

  void Wait() {
    std::unique_lock<std::mutex> lock(mutex_);
    if (!cv_.wait_for(lock, kTimeout, [this] { return notified_; })) {
      fprintf(stderr, "Timed out while waiting for event\n");
      abort();
    }
  }

  void Notify() {
    std::unique_lock<std::mutex> lock(mutex_);
    notified_ = true;
    cv_.notify_one();
  }
};

class MyDataSource : public perfetto::DataSource<MyDataSource> {
 public:
  MyDataSource();
  MOCK_METHOD1(OnSetup, void(const SetupArgs&));
  MOCK_METHOD1(OnStart, void(const StartArgs&));
  MOCK_METHOD1(OnStop, void(const StopArgs&));
};

struct TestDataSourceHandle {
  WaitableEvent on_create;
  WaitableEvent on_setup;
  WaitableEvent on_start;
  WaitableEvent on_stop;
  perfetto::DataSourceBase* instance;
  perfetto::DataSourceConfig config;
};

struct TestTracingSessionHandle {
  perfetto::TracingSession* get() { return session.get(); }

  // Blocks until all the trace data has been read.
  std::vector<uint8_t> ReadTrace() {
    std::vector<uint8_t> raw_trace;
    WaitableEvent on_data;
    session->ReadTrace([&raw_trace, &on_data](
                           perfetto::TracingSession::ReadTraceCallbackArgs cb) {
      auto* data = reinterpret_cast<const uint8_t*>(cb.data);
      raw_trace.insert(raw_trace.end(), data, data + cb.size);
      if (!cb.has_more)
        on_data.Notify();
    });
    on_data.Wait();
    return raw_trace;
  }

  std::unique_ptr<perfetto::TracingSession> session;
  WaitableEvent on_stop;
};

class PerfettoApiTest : public ::testing::Test {
 public:
  static PerfettoApiTest* instance;

  void SetUp() override {
    instance = this;
    perfetto::TracingInitArgs args;
    args.backends = perfetto::kInProcessBackend;
    perfetto::Tracing::Initialize(args);
  }

  void TearDown() override { instance = nullptr; }

  MOCK_METHOD1(DataSourceCtor, void(MyDataSource*));

  template <typename DataSourceType>
  TestDataSourceHandle* RegisterDataSource(std::string name) {
    EXPECT_EQ(data_sources_.count(name), 0);
    TestDataSourceHandle* handle = &data_sources_[name];
    perfetto::DataSourceDescriptor dsd;
    dsd.set_name(name);
    DataSourceType::Register(dsd);

    EXPECT_CALL(*this, DataSourceCtor(_))
        .WillOnce(Invoke([handle](MyDataSource* ds) {
          handle->instance = ds;
          handle->on_create.Notify();
          EXPECT_CALL(*ds, OnSetup(_))
              .WillOnce(Invoke([handle](const MyDataSource::SetupArgs& sa) {
                handle->config = *sa.config;  // Deliberate copy.
                handle->on_setup.Notify();
              }));
          EXPECT_CALL(*ds, OnStart(_)).WillOnce(InvokeWithoutArgs([handle] {
            handle->on_start.Notify();
          }));
          EXPECT_CALL(*ds, OnStop(_)).WillOnce(InvokeWithoutArgs([handle] {
            handle->on_stop.Notify();
          }));
        }));

    return handle;
  }

  TestTracingSessionHandle* NewTrace(const perfetto::TraceConfig& cfg) {
    sessions_.emplace_back();
    TestTracingSessionHandle* handle = &sessions_.back();
    handle->session =
        perfetto::Tracing::NewTrace(perfetto::BackendType::kInProcessBackend);
    handle->session->SetOnStopCallback([handle] { handle->on_stop.Notify(); });
    handle->session->Setup(cfg);
    return handle;
  }

  std::map<std::string, TestDataSourceHandle> data_sources_;
  std::list<TestTracingSessionHandle> sessions_;  // Needs stable pointers.
};

PerfettoApiTest* PerfettoApiTest::instance;

MyDataSource::MyDataSource() {
  PerfettoApiTest::instance->DataSourceCtor(this);
}

TEST_F(PerfettoApiTest, OneDataSourceOneEvent) {
  auto* data_source = RegisterDataSource<MyDataSource>("my_data_source");

  // Setup the trace config.
  perfetto::TraceConfig cfg;
  cfg.set_duration_ms(500);
  cfg.add_buffers()->set_size_kb(1024);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("my_data_source");
  ds_cfg->set_legacy_config("test config");

  // Create a new trace session.
  auto* tracing_session = NewTrace(cfg);

  MyDataSource::Trace([](MyDataSource::TraceContext) {
    FAIL() << "Should not be called because the trace not started yet";
  });

  tracing_session->get()->Start();
  data_source->on_setup.Wait();
  EXPECT_EQ(data_source->config.legacy_config(), "test config");
  data_source->on_start.Wait();

  // Emit one trace event.
  std::atomic<int> trace_lambda_calls{0};
  MyDataSource::Trace([&trace_lambda_calls](MyDataSource::TraceContext ctx) {
    auto packet = ctx.NewTracePacket();
    packet->set_timestamp(42);
    packet->set_for_testing()->set_str("event 1");
    trace_lambda_calls++;
    packet->Finalize();

    // The SMB scraping logic will skip the last packet because it cannot
    // guarantee it's finalize. Create an empty packet so we get the previous
    // one and the empty one is the ignored.
    packet = ctx.NewTracePacket();
  });

  data_source->on_stop.Wait();
  tracing_session->on_stop.Wait();
  EXPECT_EQ(trace_lambda_calls, 1);

  std::vector<uint8_t> raw_trace = tracing_session->ReadTrace();
  ASSERT_GE(raw_trace.size(), 0u);

  perfetto::protos::Trace trace;
  ASSERT_TRUE(trace.ParseFromArray(raw_trace.data(), int(raw_trace.size())));
  bool test_packet_found = false;
  for (const auto& packet : trace.packet()) {
    if (!packet.has_for_testing())
      continue;
    EXPECT_FALSE(test_packet_found);
    EXPECT_EQ(packet.timestamp(), 42U);
    EXPECT_EQ(packet.for_testing().str(), "event 1");
    test_packet_found = true;
  }
  EXPECT_TRUE(test_packet_found);
}

}  // namespace

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(MyDataSource);
