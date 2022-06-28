/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "src/traced/probes/statsd/statsd_data_source.h"

#include <stdlib.h>

#include "perfetto/base/task_runner.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/subprocess.h"
#include "perfetto/protozero/scattered_heap_buffer.h"
#include "perfetto/tracing/core/data_source_config.h"

#include "protos/perfetto/config/statsd/statsd_tracing_config.pbzero.h"
#include "protos/perfetto/trace/statsd/statsd_atom.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/third_party/statsd/shell_config.pbzero.h"

namespace perfetto {
namespace {}  // namespace

// static
const ProbesDataSource::Descriptor StatsdDataSource::descriptor = {
    /*name*/ "android.statsd",
    /*flags*/ Descriptor::kHandlesIncrementalState,
    /*fill_descriptor_func*/ nullptr,
};

StatsdDataSource::StatsdDataSource(base::TaskRunner* task_runner,
                                   TracingSessionID session_id,
                                   std::unique_ptr<TraceWriter> writer,
                                   const DataSourceConfig& ds_config)
    : ProbesDataSource(session_id, &descriptor),
      task_runner_(task_runner),
      writer_(std::move(writer)),
      subprocess_({"/system/bin/cmd", "stats", "data-subscribe"}),
      pipe_(base::Pipe::Create(base::Pipe::Flags::kRdNonBlock)),
      weak_factory_(this) {
  using protos::pbzero::StatsdTracingConfig;
  using protos::pbzero::StatsdPullAtomConfig;
  StatsdTracingConfig::Decoder cfg(ds_config.statsd_tracing_config_raw());

  protozero::HeapBuffered<::perfetto::protos::pbzero::StatsdShellSubscription>
      msg;

  for (auto pull_it = cfg.pull_config(); pull_it; ++pull_it) {
    StatsdPullAtomConfig::Decoder pull_cfg(*pull_it);

    constexpr int32_t kDefaultPullFreqMs = 5000;
    int32_t pull_freq_ms = kDefaultPullFreqMs;
    if (pull_cfg.has_pull_frequency_ms()) {
      pull_freq_ms = pull_cfg.pull_frequency_ms();
    }

    for (auto it = pull_cfg.raw_pull_atom_id(); it; ++it) {
      auto* pulled_msg = msg->add_pulled();
      pulled_msg->set_freq_millis(pull_freq_ms);

      for (auto package = pull_cfg.packages(); package; ++package) {
        pulled_msg->add_packages(*package);
      }

      auto* matcher_msg = pulled_msg->set_matcher();
      matcher_msg->set_atom_id(*it);
    }
    for (auto it = pull_cfg.pull_atom_id(); it; ++it) {
      auto* pulled_msg = msg->add_pulled();
      pulled_msg->set_freq_millis(pull_freq_ms);

      for (auto package = pull_cfg.packages(); package; ++package) {
        pulled_msg->add_packages(*package);
      }

      auto* matcher_msg = pulled_msg->set_matcher();
      matcher_msg->set_atom_id(*it);
    }
  }

  for (auto it = cfg.push_atom_id(); it; ++it) {
    auto* matcher_msg = msg->add_pushed();
    matcher_msg->set_atom_id(*it);
  }
  for (auto it = cfg.raw_push_atom_id(); it; ++it) {
    auto* matcher_msg = msg->add_pushed();
    matcher_msg->set_atom_id(*it);
  }

  shell_subscription_ = msg.SerializeAsString();
}

StatsdDataSource::~StatsdDataSource() = default;

void StatsdDataSource::Start() {
  PERFETTO_ELOG("StatsdDataSource::Start()");

  subprocess_.args.stdin_mode = base::Subprocess::InputMode::kBuffer;
  subprocess_.args.stdout_mode = base::Subprocess::OutputMode::kFd;
  subprocess_.args.stderr_mode = base::Subprocess::OutputMode::kInherit;
  subprocess_.args.out_fd = std::move(pipe_.wr);

  // XXX: Deeply suspect:
  std::string body = shell_subscription_;
  size_t size = body.size();
  std::string input(size + sizeof(size), '\0');
  memcpy(&input[0], &size, sizeof(size));
  memcpy(&input[0] + sizeof(size), body.data(), size);

  subprocess_.args.input = input;
  subprocess_.Start();

  Poll();
}

// XXX: Change to be fd watch based?
void StatsdDataSource::Poll() {
  constexpr uint64_t kPollDelayMs = 100;
  PERFETTO_ELOG("StatsdDataSource::Poll()");
  base::Subprocess::Status status = subprocess_.Poll();
  if (status == base::Subprocess::kTerminated) {
    PERFETTO_ELOG("statsd %d", subprocess_.returncode());
    return;
  }

  ssize_t rd =
      PERFETTO_EINTR(read(pipe_.rd.get(), &buffer_, kBufferSize - used_));
  if (rd < 0) {
    if (base::IsAgain(errno)) {
      auto weak_this = weak_factory_.GetWeakPtr();
      task_runner_->PostDelayedTask(
          [weak_this] {
            if (weak_this) {
              weak_this->Poll();
            }
          },
          kPollDelayMs);
      return;
    } else {
      PERFETTO_PLOG("Bad read! %zd", rd);
    }
  }
  used_ += static_cast<size_t>(rd);

  TraceWriter::TracePacketHandle packet;
  PERFETTO_ELOG("used_: %zu", used_);
  size_t i = 0;
  while (used_ - i >= sizeof(size_t)) {
    size_t sz = 0;
    memcpy(&sz, &buffer_[i], sizeof(size_t));
    if (i + sizeof(size_t) + sz > used_) {
      break;
    }

    i += sizeof(size_t);

    if (sz == 0) {
      continue;
    }

    packet = writer_->NewTracePacket();
    packet->set_timestamp(static_cast<uint64_t>(base::GetBootTimeNs().count()));
    auto* atom = packet->set_statsd_atom();
    atom->AppendRawProtoBytes(reinterpret_cast<uint8_t*>(&buffer_[i]), sz);
    packet->Finalize();

    i += sz;
  }
  if (i > 0) {
    memcpy(&buffer_, &buffer_[i], used_ - i);
    used_ -= i;
  }

  auto weak_this = weak_factory_.GetWeakPtr();
  task_runner_->PostDelayedTask(
      [weak_this] {
        if (weak_this) {
          weak_this->Poll();
        }
      },
      kPollDelayMs);
}

base::WeakPtr<StatsdDataSource> StatsdDataSource::GetWeakPtr() const {
  return weak_factory_.GetWeakPtr();
}

void StatsdDataSource::Flush(FlushRequestID, std::function<void()> callback) {
  writer_->Flush(callback);
}

void StatsdDataSource::ClearIncrementalState() {
  PERFETTO_DLOG("StatsdDataSource clearing incremental state.");
}

}  // namespace perfetto
