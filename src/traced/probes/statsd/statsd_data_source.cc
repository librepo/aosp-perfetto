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
#include "perfetto/ext/base/subprocess.h"
#include "perfetto/tracing/core/data_source_config.h"

#include "protos/perfetto/config/statsd/statsd_config.pbzero.h"
#include "protos/perfetto/trace/statsd/statsd.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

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
      weak_factory_(this) {
  using protos::pbzero::StatsdConfig;
  StatsdConfig::Decoder cfg(ds_config.statsd_config_raw());
}

StatsdDataSource::~StatsdDataSource() = default;

void StatsdDataSource::Start() {
  subprocess_.args.stdin_mode = base::Subprocess::InputMode::kBuffer;
  subprocess_.args.stdout_mode = base::Subprocess::OutputMode::kInherit;
  subprocess_.args.stderr_mode = base::Subprocess::OutputMode::kInherit;
  subprocess_.Start();
  // p.args.out_fd = base::Pipe::Create();

  auto weak_this = weak_factory_.GetWeakPtr();
  task_runner_->PostDelayedTask(
      [weak_this] {
        if (weak_this) {
          weak_this->Foo();
        }
      },
      1000);
}

void StatsdDataSource::Foo() {}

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
