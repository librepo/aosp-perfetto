#include "test/stress_test/stress_producer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <list>
#include <random>
#include <thread>

#include "out/mac_debug/gen/protos/perfetto/config/test_config.gen.h"
#include "out/mac_debug/gen/protos/perfetto/trace/test_event.pbzero.h"
#include "protos/perfetto/config/test_config.gen.h"
#include "protos/perfetto/trace/test_event.pbzero.h"

#include "perfetto/base/time.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/tracing.h"

namespace perfetto {
namespace {

class StressTestDataSource : public DataSource<StressTestDataSource> {
 public:
  constexpr static BufferExhaustedPolicy kBufferExhaustedPolicy =
      BufferExhaustedPolicy::kStall;

  void OnSetup(const SetupArgs& args) override;
  void OnStart(const StartArgs&) override;
  void OnStop(const StopArgs&) override;

 private:
  class Worker {
   public:
    explicit Worker(uint32_t id) : id_(id) {}
    void Start(protos::gen::TestConfig*);
    void Stop();
    ~Worker() { Stop(); }

   private:
    void WorkerMain(uint32_t worker_id);
    void FillPayload(protos::pbzero::TestEvent*, uint32_t seq);

    const uint32_t id_;
    std::thread thread_;
    std::atomic<bool> quit_;
    protos::gen::TestConfig* cfg_;
    std::minstd_rand0 rnd_seq_;

    // Use a different engine for the generation of random value, keep rnd_seq_
    // dedicated to generating deterministic sequences.
    std::minstd_rand0 rnd_gen_;
  };

  std::list<Worker> workers_;
  protos::gen::TestConfig cfg_;
};

void StressTestDataSource::OnSetup(const SetupArgs& args) {
  cfg_ = args.config->for_testing();
  for (uint32_t i = 0; i < cfg_.num_threads(); ++i)
    workers_.emplace_back(i);
}

void StressTestDataSource::OnStart(const StartArgs&) {
  for (auto& worker : workers_)
    worker.Start(&cfg_);
}

void StressTestDataSource::OnStop(const StopArgs&) {
  for (auto& worker : workers_)
    worker.Stop();
  workers_.clear();
}

void StressTestDataSource::Worker::Start(protos::gen::TestConfig* cfg) {
  cfg_ = cfg;
  quit_.store(false);
  thread_ = std::thread(&StressTestDataSource::Worker::WorkerMain, this, id_);
}

void StressTestDataSource::Worker::Stop() {
  if (!thread_.joinable() || quit_)
    return;
  PERFETTO_DLOG("Stopping worker %u", id_);
  quit_.store(true);
  thread_.join();
}

void StressTestDataSource::Worker::WorkerMain(uint32_t worker_id) {
  PERFETTO_DLOG("Worker %u starting", worker_id);
  rnd_seq_ = std::minstd_rand0(cfg_->seed());

  std::normal_distribution<> rate_dist{cfg_->rate_mean(), cfg_->rate_stddev()};

  int64_t t_start = base::GetBootTimeNs().count();
  int64_t num_msgs = 0;
  int64_t msg_period_ns = 100000000;
  if (cfg_->max_messages_per_second() > 0)
    msg_period_ns = static_cast<int64_t>(1e9 / cfg_->max_messages_per_second());

  const int64_t max_msgs = cfg_->message_count()
                               ? static_cast<int64_t>(cfg_->message_count())
                               : INT64_MAX;
  bool is_last = false;
  for (; !is_last; ++num_msgs) {
    is_last = quit_ || num_msgs >= max_msgs;

    int64_t now = base::GetBootTimeNs().count();
    double period_ns = 1e9 / rate_dist(rnd_gen_);
    period_ns = isnan(period_ns) || period_ns == 0.0 ? 1 : period_ns;
    double expected_msgs = static_cast<double>(now - t_start) / period_ns;
    int64_t delay_ns = 0;
    if (static_cast<int64_t>(expected_msgs) < num_msgs)
      delay_ns = static_cast<int64_t>(period_ns);
    std::this_thread::sleep_for(
        std::chrono::nanoseconds(static_cast<int64_t>(delay_ns)));

    StressTestDataSource::Trace([&](StressTestDataSource::TraceContext ctx) {
      const uint32_t seq = static_cast<uint32_t>(rnd_seq_());
      auto packet = ctx.NewTracePacket();
      packet->set_timestamp(static_cast<uint64_t>(now));
      auto* test_event = packet->set_for_testing();
      test_event->set_seq_value(seq);
      test_event->set_counter(static_cast<uint64_t>(num_msgs + 1));
      if (is_last)
        test_event->set_is_last(true);

      FillPayload(test_event, seq);
      // PERFETTO_DLOG(". %.2f", num_msgs * 1e9 / (now - t_start));  // DNS
    });  // Trace().

  }  // while (!quit)
  PERFETTO_DLOG("Worker done");
}

void StressTestDataSource::Worker::FillPayload(
    protos::pbzero::TestEvent* test_event,
    uint32_t seq) {
  // Write the payload in two halves, optionally with some delay in the
  // middle.
  auto* root_payload = test_event->set_payload();
  std::normal_distribution<> msg_size_dist{cfg_->payload_mean(),
                                           cfg_->payload_stddev()};
  auto payload_size =
      static_cast<uint32_t>(std::max(std::round(msg_size_dist(rnd_gen_)), 0.0));
  PERFETTO_DLOG("Writing payload seq:%u size:%u KB", seq, payload_size/1024);
  std::string buf;
  buf.resize(payload_size / 2);
  for (size_t i = 0; i < buf.size(); ++i) {
    buf[i] = static_cast<char>(33 + ((seq + i) % 64));  // Stay ASCII.
  }
  root_payload->add_str(buf);
  if (cfg_->payload_write_time_ms() > 0) {
    std::this_thread::sleep_for(
        std::chrono::milliseconds(cfg_->payload_write_time_ms()));
  }
  root_payload->add_str(buf);
}
}  // namespace

PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS(StressTestDataSource);

}  // namespace perfetto

int main(int argc, char** argv) {
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kSystemBackend;

  // By default we pass all the producer settings in the trace config.
  // Some settings, however, (e.g., SMB config) need to be available before
  // we connect to the tracing service, hence why using the cmdline here.
  for (int i = 1; i < argc; ++i) {
    std::string arg(argv[i]);
    auto v = perfetto::base::SplitString(arg, "=");
    if (v.size() != 2)
      PERFETTO_FATAL("All args must be of the form key=value");
    auto opt_value = perfetto::base::StringToUInt32(v[1]);
    if (!opt_value.has_value())
      PERFETTO_FATAL("Values must be numeric, %s is not", v[1].c_str());
    if (v[0] == "page_size_kb") {
      args.shmem_page_size_hint_kb = *opt_value;
    } else if (v[0] == "smb_size_kb") {
      args.shmem_size_hint_kb = *opt_value;
    } else {
      PERFETTO_FATAL("Unknown key \"%s\"", v[1].c_str());
    }
  }

  perfetto::Tracing::Initialize(args);

  perfetto::DataSourceDescriptor dsd;
  dsd.set_name("perfetto.stress_test");
  perfetto::StressTestDataSource::Register(dsd);

  for (;;) {
    sleep(1);
  }
}
