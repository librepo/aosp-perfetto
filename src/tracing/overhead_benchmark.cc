// Copyright (C) 2020 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <benchmark/benchmark.h>

#include <fcntl.h>
#include <algorithm>
#include <random>
#include <tuple>

#define PERFETTO_TRACK_EVENT_NAMESPACE overhead_benchmark

#include "perfetto/tracing.h"
#include "protos/perfetto/trace/test_event.pbzero.h"
#include "protos/perfetto/trace/track_event/log_message.pbzero.h"

PERFETTO_DEFINE_CATEGORIES(perfetto::Category("category"));
PERFETTO_TRACK_EVENT_STATIC_STORAGE();

namespace {

class BM_OverheadBenchmark : public benchmark::Fixture {
 public:
  static constexpr int kNumBatches = 1000;
  static constexpr int kBatchSize = 1000;
  enum Mode { kNoTracing = 0, kTraceLambda, kTraceEvent };

  void SetUp(const benchmark::State&) override;
  void TearDown(const benchmark::State&) override;
  void RunOneIteration();

  struct Node {
    double d_val;
    int64_t i_val;

    bool operator<(const Node& o) const {
      return std::tie(d_val, i_val) < std::tie(o.d_val, o.i_val);
    }
  };
  Mode mode_ = kNoTracing;
  std::vector<std::vector<Node>> batches_;
  std::vector<int64_t> checksums_;
  std::unique_ptr<perfetto::TracingSession> tracing_session_;
};

void BM_OverheadBenchmark::SetUp(const benchmark::State&) {
  std::minstd_rand0 rnd(0);
  for (int n = 0; n < kNumBatches; ++n) {
    std::vector<Node> batch;
    batch.reserve(kBatchSize);
    for (int i = 0; i < kBatchSize; ++i) {
      Node node{static_cast<double>(rnd()), static_cast<int64_t>(rnd())};
      batch.emplace_back(std::move(node));
    }
    batches_.emplace_back(std::move(batch));
  }
  checksums_.resize(batches_.size());

  // Start tracing.
  perfetto::TracingInitArgs args;
  args.backends = perfetto::kInProcessBackend;
  perfetto::Tracing::Initialize(args);
  // TODO smb.

  overhead_benchmark::TrackEvent::Register();

  perfetto::TraceConfig cfg;
  cfg.set_write_into_file(true);
  cfg.add_buffers()->set_size_kb(32768);
  auto* ds_cfg = cfg.add_data_sources()->mutable_config();
  ds_cfg->set_name("track_event");
  tracing_session_ = perfetto::Tracing::NewTrace(perfetto::kInProcessBackend);
  int fd = open("overhead_benchmark.pftrace", O_RDWR | O_CREAT, 0644);
  tracing_session_->Setup(cfg, fd);
  tracing_session_->StartBlocking();
  close(fd);  // The service dup()s the FD.
}

void BM_OverheadBenchmark::TearDown(const benchmark::State&) {
  if (tracing_session_) {
    overhead_benchmark::TrackEvent::Flush();
    tracing_session_->StopBlocking();
  }
}

void BM_OverheadBenchmark::RunOneIteration() {
  size_t batch_idx = 0;
  auto iterate_one_batch = [&](const std::vector<Node>& batch_orig) {
    // Make a copy so the workload is consistent.
    auto batch = batch_orig;
    std::sort(batch.begin(), batch.end());
    int64_t i_sum = 0;
    double d_sum = 0;
    for (size_t n = 0; n < batch.size(); ++n) {
      i_sum += static_cast<int64_t>(n) * batch[n].i_val;
      d_sum += n * batch[n].d_val;
    }
    const auto csum = i_sum + static_cast<int64_t>(d_sum);
    if (checksums_[batch_idx] == 0) {
      PERFETTO_CHECK(csum != 0);  // I feel lucky.
      checksums_[batch_idx] = csum;
    } else {
      PERFETTO_CHECK(csum == checksums_[batch_idx]);
    }
    batch_idx++;
  };  // iterate_one_batch.

  // PERFETTO_LOG("RunOneIter %zu, mode=%d", batches_.size(), mode_);
  for (const auto& batch : batches_) {
    if (mode_ == kNoTracing) {
      iterate_one_batch(batch);
    } else if (mode_ == kTraceEvent) {
      TRACE_EVENT("category", "batch");
      iterate_one_batch(batch);
    } else if (mode_ == kTraceLambda) {
      overhead_benchmark::TrackEvent::Trace(
          [&](overhead_benchmark::TrackEvent::TraceContext ctx) {
            auto packet = ctx.NewTracePacket();
            packet->set_timestamp(42);
            packet->set_for_testing()->set_str("batch");
          });
      iterate_one_batch(batch);
    }
  }
}

BENCHMARK_DEFINE_F(BM_OverheadBenchmark, Baseline)(benchmark::State& state) {
  mode_ = kNoTracing;
  while (state.KeepRunning()) {
    RunOneIteration();
    benchmark::ClobberMemory();
  }
}

BENCHMARK_DEFINE_F(BM_OverheadBenchmark, TraceLambda)(benchmark::State& state) {
  mode_ = getenv("PLACEBO") == nullptr ? kTraceLambda : kNoTracing;
  while (state.KeepRunning()) {
    RunOneIteration();
    benchmark::ClobberMemory();
  }
}

BENCHMARK_DEFINE_F(BM_OverheadBenchmark, TraceEvent)(benchmark::State& state) {
  mode_ = getenv("PLACEBO") == nullptr ? kTraceEvent : kNoTracing;
  while (state.KeepRunning()) {
    RunOneIteration();
    benchmark::ClobberMemory();
  }
}

}  // namespace

#define ITERS 100
BENCHMARK_REGISTER_F(BM_OverheadBenchmark, Baseline)->Iterations(ITERS);
BENCHMARK_REGISTER_F(BM_OverheadBenchmark, TraceLambda)->Iterations(ITERS);
BENCHMARK_REGISTER_F(BM_OverheadBenchmark, TraceEvent)->Iterations(ITERS);
