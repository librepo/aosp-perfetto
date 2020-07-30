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
#include "perfetto/protozero/proto_utils.h"
#include "perfetto/tracing.h"
#include "perfetto/tracing/core/forward_decls.h"
#include "perfetto/tracing/core/trace_config.h"
#include "src/base/test/utils.h"

#include "protos/perfetto/config/test_config.gen.h"
#include "protos/perfetto/trace/test_event.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

struct Scene {
  uint32_t num_producer_processes = 1;
  uint32_t num_threads_per_process = 1;
  uint32_t duration_ms = 1000;
};

struct ParserContext {
  struct WriterThread {
    uint32_t last_seq = 0;
    uint64_t out_of_sync_errors = 0;
    uint64_t packets_seen = 0;
    std::minstd_rand0 rnd_engine;
  };

  // One for each trusted_packet_sequence_id.
  std::map<uint32_t, WriterThread> threads;
};

class TestHarness {
 public:
  void RunScene(const Scene&);
  void ReadbackTrace(ParserContext*);

 private:
  void AddFailure(const char* fmt, ...) PERFETTO_PRINTF_FORMAT(2, 3);
  void ParseTracePacket(const uint8_t*, size_t, ParserContext* ctx);

  std::vector<std::string> subproc_env_;
  std::string trace_out_path_ = "/tmp/stress_test.pftrace";  // TODO
};

void TestHarness::AddFailure(const char* fmt, ...) {
  char log_msg[512];
  va_list args;
  va_start(args, fmt);
  vsnprintf(log_msg, sizeof(log_msg), fmt, args);
  va_end(args);

  PERFETTO_ELOG("FAIL: %s", log_msg);
  // TODO here; DNS
}

void TestHarness::ReadbackTrace(ParserContext* ctx) {
  using namespace protozero::proto_utils;
  auto fd = base::OpenFile(trace_out_path_, O_RDONLY);
  if (!fd)
    return AddFailure("Trace file does not exist");
  const off_t file_size = lseek(*fd, 0, SEEK_END);
  if (file_size <= 0)
    return AddFailure("Trace file is empty");
  PERFETTO_CHECK(file_size > 0);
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
                                   ParserContext* ctx) {
  protos::pbzero::TracePacket::Decoder packet(start, size);
  if (!packet.has_for_testing())
    return;

  const uint32_t seq_id = packet.trusted_packet_sequence_id();

  protos::pbzero::TestEvent::Decoder te(packet.for_testing());
  auto t_it = ctx->threads.find(seq_id);
  bool is_first_packet = false;
  if (t_it == ctx->threads.end()) {
    is_first_packet = true;
    t_it = ctx->threads.emplace(seq_id, ParserContext::WriterThread()).first;
  }
  ParserContext::WriterThread& thd = t_it->second;

  ++thd.packets_seen;
  if (is_first_packet) {
    thd.rnd_engine = std::minstd_rand0(te.seq_value());
  } else {
    const uint32_t expected = static_cast<uint32_t>(thd.rnd_engine());
    if (te.seq_value() != expected) {
      thd.rnd_engine = std::minstd_rand0(te.seq_value());  // Resync the engine.
      thd.out_of_sync_errors++;
      return AddFailure(
          "TestEvent seq mismatch for sequence %u. Expected %u got %u", seq_id,
          expected, te.seq_value());
    }
  }

  // TODO check string payload.

  // PERFETTO_LOG("%u", te.seq_value());
}

void TestHarness::RunScene(const Scene& scene) {
  subproc_env_.emplace_back("PERFETTO_PRODUCER_SOCK_NAME=/tmp/prod");
  subproc_env_.emplace_back("PERFETTO_CONSUMER_SOCK_NAME=/tmp/cons");
  std::string bin_dir = base::GetCurExecutableDir();

  // Start the service.
  base::Subprocess traced({bin_dir + "/traced"});
  traced.args.env = subproc_env_;
  traced.Start();
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  PERFETTO_CHECK(traced.Poll() == base::Subprocess::kRunning);

  // Start the producer processes.
  std::list<base::Subprocess> producers;
  for (uint32_t i = 0; i < scene.num_producer_processes; ++i) {
    producers.emplace_back(base::Subprocess({bin_dir + "/stress_producer"}));
    producers.back().args.env = subproc_env_;
    producers.back().Start();
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  for (auto& producer : producers)
    PERFETTO_CHECK(producer.Poll() == base::Subprocess::kRunning);

  // Start the consumer.
  perfetto::TraceConfig cfg;
  cfg.set_duration_ms(scene.duration_ms);
  cfg.add_buffers()->set_size_kb(4096);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("perfetto.stress_test");
  auto* test_cfg = ds_cfg->mutable_for_testing();
  test_cfg->set_message_count(30);
  test_cfg->set_max_messages_per_second(1000);

  base::Subprocess consumer(
      {bin_dir + "/perfetto", "-c", "-", "-o", trace_out_path_.c_str()});
  consumer.args.env = subproc_env_;
  consumer.args.input = cfg.SerializeAsString();
  unlink(trace_out_path_.c_str());
  consumer.Start();
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  PERFETTO_CHECK(consumer.Poll() == base::Subprocess::kRunning);

  if (!consumer.Wait(static_cast<int>(scene.duration_ms + 5000))) {
    AddFailure("Consumer didn't quit in time");
    consumer.KillAndWaitForTermination();
  }

  // Stop
  consumer.KillAndWaitForTermination(SIGTERM);
  producers.clear();  // Subprocess' dtor calls KillAndWaitForTermination().
  traced.KillAndWaitForTermination();

  // Verify
  ParserContext ctx;
  ReadbackTrace(&ctx);
  auto exp_thd = scene.num_producer_processes * scene.num_threads_per_process;
  if (ctx.threads.size() != exp_thd) {
    AddFailure("Trace sequences mismatch. Expected %u sequences, got %zu",
               exp_thd, ctx.threads.size());
  }
  for (const auto& it : ctx.threads) {
    const auto& thd = it.second;
    if (thd.out_of_sync_errors > 0) {
      AddFailure("Sequence %u had %" PRIu64 " packets out of sync", it.first,
                 thd.out_of_sync_errors);
    }
  }
  PERFETTO_ILOG("Threads: %zu", ctx.threads.size());
}

}  // namespace perfetto

// TODO nested messages.
// TODO bursts.
// TODO force losses and check that the last_dropped flag is consistent.
// Flushes and scraping.

////////////////////

int main() {
  perfetto::TestHarness th;
  perfetto::Scene scene;
  scene.num_producer_processes = 4;
  th.RunScene(scene);
}
