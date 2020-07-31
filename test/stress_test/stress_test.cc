/*
 * Copyright (C) 2020 The Android Open Source Project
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

#include <signal.h>
#include <stdarg.h>
#include <sys/mman.h>

#include <chrono>
#include <list>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "out/mac_debug/gen/protos/perfetto/trace/test_event.pbzero.h"
#include "out/mac_debug/gen/protos/perfetto/trace/trace_packet.pbzero.h"
#include "perfetto/base/compiler.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/subprocess.h"
#include "perfetto/ext/base/utils.h"
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/tracing.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "perfetto/tracing/core/trace_config.h"
#include "src/base/test/utils.h"

#include "protos/perfetto/config/test_config.gen.h"
#include "protos/perfetto/trace/test_event.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

// TODO nested messages.
// TODO bursts.
// TODO force losses and check that the last_dropped flag is consistent.
// Flushes and scraping.
// TODO check data losses.
// TODO multibuffer
// TODO write_into_file
// TODO DISCARD vs RING
// TODO expect num packets
// TODO vary page size, smb size
// BufferExhaustedPolicy kStall vs kDrop

namespace perfetto {
namespace {

struct SigHandlerCtx {
  std::atomic<bool> aborted{};
  std::vector<int> pids_to_kill;
};
SigHandlerCtx* g_sig;

struct TestConfig {
  const char* name;
  uint32_t num_processes;
  uint32_t num_threads_per_process;
  char buf_mode;  // 'R' = RING, 'D': Discard
  uint32_t buf_size_kb;
  uint32_t duration_ms;
  uint32_t message_count;
  double rate_mean;
  double rate_stddev;
  double payload_mean;
  double payload_stddev;
  uint32_t payload_write_time_ms;
  uint32_t flush_period_ms;
  uint32_t smb_size_kb;
  uint32_t page_size_kb;
};

struct TestResult {
  const TestConfig* cfg = nullptr;
  uint32_t run_time_ms = 0;
  uint32_t trace_size_kb = 0;
  uint32_t num_packets = 0;
  uint32_t num_errors;
  base::Subprocess::ResourceUsage svc_rusage;
  base::Subprocess::ResourceUsage prod_rusage;
};

// clang-format off
const TestConfig g_configs[] = {
// name            procs thds mode buf_kb   dur_ms  msgs    rate (mean,std)  msg_size (mean,std)  wr_ms  flush_ms  shmem_kb  page_kb
// {"single-simple",  1,    1,   'D', 4096,    3000,  2000,    1000.0, 1.0,    64.0, 32.0,          0,    0,        0,        0      },
{"single-heavy",   1,    1,   'D', 512000,  3000,  2000,    1.0,  1.0,       1e6, 1e4,            0,    0,        0,        0      },

// 32 processes writing 50K events/sec of ~100B each = 160 MB/s
// {"many-little",    32,    1,  'D', 512000,  2000,  0,   10e3, 1e3,     100.0, 10.0,          0,    0,        0,        0      },

// {"multi",   10,   1,   'D', 96000,   10000,  10000,  1000.0, 1.0,     4096.0, 1000.0,      0,     250,      0,        0      },
// {"multi2",  2,   1,   'D', 4000,   10000,  10000,  1e3,    1.0,     4096.0, 1000.0,      0,     250,      0,        0      },
};
// clang-format on

struct ParsedTraceStats {
  struct WriterThread {
    uint64_t packets_seen = 0;
    bool last_seen = false;
    uint32_t last_seq = 0;
    uint64_t seq_errors = 0;
    uint64_t counter_errors = 0;
    std::minstd_rand0 rnd_engine;
  };

  // One for each trusted_packet_sequence_id.
  std::map<uint32_t, WriterThread> threads;
};

class TestHarness {
 public:
  void RunConfig(const TestConfig&, bool verbose);
  const std::list<TestResult>& test_results() const { return test_results_; }

 private:
  void ReadbackTrace(const std::string&, ParsedTraceStats*);
  void ParseTracePacket(const uint8_t*, size_t, ParsedTraceStats* ctx);
  void AddFailure(const char* fmt, ...) PERFETTO_PRINTF_FORMAT(2, 3);

  std::vector<std::string> subproc_env_;
  std::list<TestResult> test_results_;
  std::string results_base_dir_ = "/tmp/stress_test";
  base::ScopedFile error_log_;
};

void TestHarness::AddFailure(const char* fmt, ...) {
  ++test_results_.back().num_errors;

  char log_msg[512];
  va_list args;
  va_start(args, fmt);
  int res = vsnprintf(log_msg, sizeof(log_msg), fmt, args);
  va_end(args);

  PERFETTO_ELOG("FAIL: %s", log_msg);

  if (res > 0 && static_cast<size_t>(res) < sizeof(log_msg) - 2) {
    log_msg[res++] = '\n';
    log_msg[res++] = '\0';
  }
  base::ignore_result(write(*error_log_, log_msg, static_cast<size_t>(res)));
}

void TestHarness::RunConfig(const TestConfig& testcfg, bool verbose) {
  test_results_.emplace_back();
  TestResult& test_result = test_results_.back();
  test_result.cfg = &testcfg;
  g_sig->pids_to_kill.clear();

  auto result_dir = results_base_dir_ + "/" + testcfg.name;
  PERFETTO_CHECK(!system(("mkdir -p " + result_dir).c_str()));
  error_log_ = base::OpenFile(result_dir + "/errors.log",
                              O_RDWR | O_CREAT | O_TRUNC, 0644);

  PERFETTO_ILOG("Starting \"%s\" - %s", testcfg.name, result_dir.c_str());

  subproc_env_.emplace_back("PERFETTO_PRODUCER_SOCK_NAME=/tmp/prod");
  subproc_env_.emplace_back("PERFETTO_CONSUMER_SOCK_NAME=/tmp/cons");
  std::string bin_dir = base::GetCurExecutableDir();

  // Start the service.
  base::Subprocess traced({bin_dir + "/traced"});
  traced.args.env = subproc_env_;
  if (!verbose) {
    traced.args.out_fd = base::OpenFile(result_dir + "/traced.log",
                                        O_RDWR | O_CREAT | O_TRUNC, 0644);
    traced.args.stderr_mode = traced.args.stdout_mode = base::Subprocess::kFd;
  }
  traced.Start();
  g_sig->pids_to_kill.emplace_back(traced.pid());
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  PERFETTO_CHECK(traced.Poll() == base::Subprocess::kRunning);

  int64_t t_start = base::GetBootTimeNs().count();

  // Start the producer processes.
  std::list<base::Subprocess> producers;
  for (uint32_t i = 0; i < testcfg.num_processes; ++i) {
    producers.emplace_back(base::Subprocess({bin_dir + "/stress_producer"}));
    auto& producer = producers.back();
    auto& args = producer.args.exec_cmd;
    if (testcfg.page_size_kb)
      args.push_back("page_size_kb=" + std::to_string(testcfg.page_size_kb));
    if (testcfg.smb_size_kb)
      args.push_back("smb_size_kb=" + std::to_string(testcfg.smb_size_kb));
    if (!verbose) {
      producer.args.out_fd =
          base::OpenFile(result_dir + "/producer." + std::to_string(i) + ".log",
                         O_RDWR | O_CREAT | O_TRUNC, 0644);
      producer.args.stderr_mode = producer.args.stdout_mode =
          base::Subprocess::kFd;
    }
    producer.args.env = subproc_env_;
    producer.Start();
    g_sig->pids_to_kill.emplace_back(producer.pid());
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  for (auto& producer : producers)
    PERFETTO_CHECK(producer.Poll() == base::Subprocess::kRunning);

  // Start the consumer.
  perfetto::TraceConfig cfg;
  cfg.set_duration_ms(testcfg.duration_ms);
  cfg.set_flush_period_ms(testcfg.flush_period_ms);
  cfg.set_flush_timeout_ms(5000);

  auto* buf_cfg = cfg.add_buffers();
  buf_cfg->set_size_kb(testcfg.buf_size_kb);
  if (testcfg.buf_mode == 'R') {
    buf_cfg->set_fill_policy(TraceConfig::BufferConfig::RING_BUFFER);
  } else if (testcfg.buf_mode == 'D') {
    buf_cfg->set_fill_policy(TraceConfig::BufferConfig::DISCARD);
  } else {
    PERFETTO_FATAL("Invalid buffer mode for testcfg %s", testcfg.name);
  }
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("perfetto.stress_test");
  auto* test_cfg = ds_cfg->mutable_for_testing();
  test_cfg->set_message_count(testcfg.message_count);
  test_cfg->set_payload_mean(testcfg.payload_mean);
  test_cfg->set_payload_stddev(testcfg.payload_stddev);
  test_cfg->set_rate_mean(testcfg.rate_mean);
  test_cfg->set_rate_stddev(testcfg.rate_stddev);
  test_cfg->set_payload_write_time_ms(testcfg.payload_write_time_ms);
  test_cfg->set_num_threads(testcfg.num_threads_per_process);

  auto trace_file_path = result_dir + "/trace";
  base::Subprocess consumer(
      {bin_dir + "/perfetto", "-c", "-", "-o", trace_file_path.c_str()});
  consumer.args.env = subproc_env_;
  consumer.args.input = cfg.SerializeAsString();
  if (!verbose) {
    consumer.args.out_fd = base::OpenFile(result_dir + "/perfetto.log",
                                          O_RDWR | O_CREAT | O_TRUNC, 0644);
    consumer.args.stderr_mode = consumer.args.stdout_mode =
        base::Subprocess::kFd;
  }
  unlink(trace_file_path.c_str());
  consumer.Start();
  g_sig->pids_to_kill.emplace_back(consumer.pid());

  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  PERFETTO_CHECK(consumer.Poll() == base::Subprocess::kRunning);

  if (!consumer.Wait(static_cast<int>(testcfg.duration_ms + 10000))) {
    AddFailure("Consumer didn't quit in time");
    consumer.KillAndWaitForTermination();
  }

  // Stop
  consumer.KillAndWaitForTermination(SIGTERM);
  for (auto& producer : producers) {
    producer.KillAndWaitForTermination();
    test_result.prod_rusage = producer.rusage();  // Only keep last one
  }
  producers.clear();
  traced.KillAndWaitForTermination();

  test_result.svc_rusage = traced.rusage();

  int64_t t_end = base::GetBootTimeNs().count();
  test_result.run_time_ms = static_cast<uint32_t>((t_end - t_start) / 1000000);

  // Verify
  ParsedTraceStats ctx;
  ReadbackTrace(trace_file_path, &ctx);
  auto exp_thd = testcfg.num_processes * testcfg.num_threads_per_process;
  if (ctx.threads.size() != exp_thd) {
    AddFailure("Trace sequences mismatch. Expected %u sequences, got %zu",
               exp_thd, ctx.threads.size());
  }
  for (const auto& it : ctx.threads) {
    uint32_t seq_id = it.first;
    const auto& thd = it.second;
    if (!thd.last_seen) {
      // TODO: why this doesn't fire all the time?
      AddFailure("Last packet not seen for sequence %u", seq_id);
    }
    if (thd.seq_errors > 0) {
      AddFailure("Sequence %u had %" PRIu64 " packets out of sync", seq_id,
                 thd.seq_errors);
    }
    if (thd.counter_errors > 0) {
      AddFailure("Sequence %u had %" PRIu64 " packets counter errors", seq_id,
                 thd.counter_errors);
    }
  }

  error_log_.reset();
  PERFETTO_ILOG("Completed \"%s\"", testcfg.name);
}

void TestHarness::ReadbackTrace(const std::string& trace_file_path,
                                ParsedTraceStats* ctx) {
  TestResult& test_result = test_results_.back();
  using namespace protozero::proto_utils;
  auto fd = base::OpenFile(trace_file_path.c_str(), O_RDONLY);
  if (!fd)
    return AddFailure("Trace file does not exist");
  const off_t file_size = lseek(*fd, 0, SEEK_END);
  if (file_size <= 0)
    return AddFailure("Trace file is empty");
  test_result.trace_size_kb = static_cast<uint32_t>(file_size / 1024);
  const uint8_t* const start = static_cast<const uint8_t*>(mmap(
      nullptr, static_cast<size_t>(file_size), PROT_READ, MAP_PRIVATE, *fd, 0));
  PERFETTO_CHECK(start != MAP_FAILED);
  const uint8_t* const end = start + file_size;

  constexpr uint8_t kTracePacketTag = MakeTagLengthDelimited(1);

  for (auto* ptr = start; (end - ptr) > 2;) {
    const uint8_t* tokenizer_start = ptr;
    if (*(ptr++) != kTracePacketTag) {
      return AddFailure("Tokenizer failure at offset %zd", ptr - start);
    }
    uint64_t packet_size = 0;
    ptr = ParseVarInt(ptr, end, &packet_size);
    const uint8_t* const packet_start = ptr;
    ptr += packet_size;
    if ((ptr - tokenizer_start) < 2 || ptr > end)
      return AddFailure("Got invalid packet size %" PRIu64 " at offset %zd",
                        packet_size,
                        static_cast<ssize_t>(packet_start - start));
    ParseTracePacket(packet_start, packet_size, ctx);
  }
}

void TestHarness::ParseTracePacket(const uint8_t* start,
                                   size_t size,
                                   ParsedTraceStats* ctx) {
  TestResult& test_result = test_results_.back();
  protos::pbzero::TracePacket::Decoder packet(start, size);
  if (!packet.has_for_testing())
    return;

  ++test_result.num_packets;
  const uint32_t seq_id = packet.trusted_packet_sequence_id();

  protos::pbzero::TestEvent::Decoder te(packet.for_testing());
  auto t_it = ctx->threads.find(seq_id);
  bool is_first_packet = false;
  if (t_it == ctx->threads.end()) {
    is_first_packet = true;
    t_it = ctx->threads.emplace(seq_id, ParsedTraceStats::WriterThread()).first;
  }
  ParsedTraceStats::WriterThread& thd = t_it->second;

  ++thd.packets_seen;
  if (te.is_last()) {
    if (thd.last_seen) {
      return AddFailure(
          "last_seen=true happened more than once for sequence %u", seq_id);
    } else {
      thd.last_seen = true;
    }
  }
  if (is_first_packet) {
    thd.rnd_engine = std::minstd_rand0(te.seq_value());
  } else {
    const uint32_t expected = static_cast<uint32_t>(thd.rnd_engine());
    if (te.seq_value() != expected) {
      thd.rnd_engine = std::minstd_rand0(te.seq_value());  // Resync the engine.
      ++thd.seq_errors;
      return AddFailure(
          "TestEvent seq mismatch for sequence %u. Expected %u got %u", seq_id,
          expected, te.seq_value());
    }
    if (te.counter() != thd.packets_seen) {
      return AddFailure(
          "TestEvent counter mismatch for sequence %u. Expected %" PRIu64
          " got %" PRIu64,
          seq_id, thd.packets_seen, te.counter());
    }
  }
  // TODO check string payload.
}

void CtrlCHandler(int) {
  g_sig->aborted.store(true);
  for (auto it = g_sig->pids_to_kill.rbegin(); it != g_sig->pids_to_kill.rend();
       it++) {
    kill(*it, SIGKILL);
  }
}

void StressTestMain(int argc, char** argv) {
  TestHarness th;

  bool verbose = false;
  for (int i = 1; i < argc; ++i) {
    if (!strcmp(argv[i], "-v"))
      verbose = true;
  }

  g_sig = new SigHandlerCtx();
  signal(SIGINT, CtrlCHandler);

  for (size_t i = 0; i < base::ArraySize(g_configs) && !g_sig->aborted; ++i) {
    const auto& cfg = g_configs[i];
    double exp_packets = std::round(cfg.rate_mean * (cfg.duration_ms/1e3) * cfg.num_processes * cfg.num_threads_per_process);
    double exp_size = exp_packets * (cfg.payload_mean + 40);
    PERFETTO_LOG("Expected: dur: %u ms, #packets: %.2f, #size: %.2f KB", cfg.duration_ms, exp_packets, exp_size / 1024);
    th.RunConfig(cfg, verbose);
  }

  for (const auto& tres : th.test_results()) {
    printf(
        "%-20s Dur: %5u ms, #P: %5u, SZ: %5u KB, #Err: %3u, svc: {cpu %5u ms, "
        "rss: %3u MB, ctx: %u/%u}, prd: {cpu %5u ms, rss: %3u "
        "MB, ctx: %u/%u}\n",
        tres.cfg->name, tres.run_time_ms, tres.num_packets, tres.trace_size_kb,
        tres.num_errors, tres.svc_rusage.cpu_time_ms(),
        tres.svc_rusage.max_rss_kb / 1024 / 1024,
        tres.svc_rusage.invol_ctx_switch, tres.svc_rusage.vol_ctx_switch,
        tres.prod_rusage.cpu_time_ms(),
        tres.prod_rusage.max_rss_kb / 1024 / 1024,
        tres.prod_rusage.invol_ctx_switch, tres.prod_rusage.vol_ctx_switch);
  }
}

}  // namespace
}  // namespace perfetto

int main(int argc, char** argv) {
  perfetto::StressTestMain(argc, argv);
}
