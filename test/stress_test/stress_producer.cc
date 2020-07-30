#include "test/stress_test/stress_producer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <random>
#include <thread>

#include "out/mac_debug/gen/protos/perfetto/config/test_config.gen.h"
#include "protos/perfetto/config/test_config.gen.h"
#include "protos/perfetto/trace/test_event.pbzero.h"

#include "perfetto/base/time.h"
#include "perfetto/tracing.h"

namespace {

class StressTestDataSource : public perfetto::DataSource<StressTestDataSource> {
 public:
  void OnSetup(const SetupArgs& args) override;
  void OnStart(const StartArgs&) override;
  void OnStop(const StopArgs&) override;

 private:
  class Worker {
   public:
    void Start(perfetto::protos::gen::TestConfig*);
    void Stop();

   private:
    void WorkerMain();

    std::thread thread_;
    std::atomic<bool> quit_;
    perfetto::protos::gen::TestConfig* cfg_;
    std::minstd_rand0 rnd_engine_;
  };

  Worker worker_;
  perfetto::protos::gen::TestConfig cfg_;
};

void StressTestDataSource::OnSetup(const SetupArgs& args) {
  cfg_ = args.config->for_testing();
}

void StressTestDataSource::OnStart(const StartArgs&) {
  worker_.Start(&cfg_);
}

void StressTestDataSource::OnStop(const StopArgs&) {
  worker_.Stop();
}

void StressTestDataSource::Worker::Start(
    perfetto::protos::gen::TestConfig* cfg) {
  cfg_ = cfg;
  quit_.store(false);
  thread_ = std::thread(&StressTestDataSource::Worker::WorkerMain, this);
}

void StressTestDataSource::Worker::Stop() {
  PERFETTO_DLOG("Stopping worker");
  quit_.store(true);
  thread_.join();
}

void StressTestDataSource::Worker::WorkerMain() {
  PERFETTO_DLOG("Worker starting");
  rnd_engine_ = std::minstd_rand0(cfg_->seed());
  int64_t t_start = perfetto::base::GetBootTimeNs().count();
  int64_t num_msgs = 0;
  int64_t msg_period_ns = 100000000;
  if (cfg_->max_messages_per_second() > 0)
    msg_period_ns = static_cast<int64_t>(1e9 / cfg_->max_messages_per_second());

  std::string payload;
  payload.resize(std::max(cfg_->message_size(), 1u));
  const int64_t max_msgs = cfg_->message_count()
                               ? static_cast<int64_t>(cfg_->message_count())
                               : INT64_MAX;

  while (!quit_.load() && num_msgs < max_msgs) {
    int64_t now = perfetto::base::GetBootTimeNs().count();
    const int64_t target_num_msg = (now - t_start) / msg_period_ns;

    for (; num_msgs < target_num_msg; ++num_msgs) {
      StressTestDataSource::Trace([&](StressTestDataSource::TraceContext ctx) {
        const uint32_t seq = static_cast<uint32_t>(rnd_engine_());
        auto packet = ctx.NewTracePacket();
        packet->set_timestamp(static_cast<uint64_t>(now));
        auto* test_packet = packet->set_for_testing();
        test_packet->set_seq_value(seq);
        // Fill the payload.
        for (size_t i = 0; i < payload.size(); ++i) {
          payload[i] = static_cast<char>(33 + ((seq + i) % 64));  // Stay ASCII.
        }
        test_packet->set_str(payload);
      });
    }  // for (num < target)

    std::this_thread::sleep_for(std::chrono::nanoseconds(msg_period_ns));
  }  // while (!quit)
  PERFETTO_DLOG("Worker done");
}

}  // namespace

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(StressTestDataSource);

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kSystemBackend;
  perfetto::Tracing::Initialize(args);

  perfetto::DataSourceDescriptor dsd;
  dsd.set_name("perfetto.stress_test");
  StressTestDataSource::Register(dsd);

  while (true) {
    sleep(1);
  }
}
