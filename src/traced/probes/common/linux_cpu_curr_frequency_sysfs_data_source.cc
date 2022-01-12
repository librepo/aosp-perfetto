/*
 * Copyright (C) 2021 The Android Open Source Project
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

#include "src/traced/probes/common/linux_cpu_curr_frequency_sysfs_data_source.h"

#include <dirent.h>
#include <sys/types.h>

#include "perfetto/base/logging.h"
#include "perfetto/base/task_runner.h"
#include "perfetto/base/time.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/tracing/core/trace_packet.h"
#include "perfetto/ext/tracing/core/trace_writer.h"
#include "perfetto/tracing/core/data_source_config.h"

#include "protos/perfetto/trace/common/cpu_curr_frequency.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

namespace {
constexpr uint32_t kDefaultPollIntervalMs = 1000;

base::Optional<uint32_t> ReadFileAsUInt32(std::string path) {
  std::string buf;
  if (!base::ReadFile(path, &buf))
    return base::nullopt;
  return base::StringToUInt32(base::StripSuffix(buf, "\n"));
}
}  // namespace

// static
const ProbesDataSource::Descriptor
    LinuxCpuCurrFrequencySysfsDataSource::descriptor = {
        /*name*/ "linux.sysfs_freq",
        /*flags*/ Descriptor::kFlagsNone,
};

LinuxCpuCurrFrequencySysfsDataSource::LinuxCpuCurrFrequencySysfsDataSource(
    DataSourceConfig cfg,
    base::TaskRunner* task_runner,
    TracingSessionID session_id,
    std::unique_ptr<TraceWriter> writer)
    : ProbesDataSource(session_id, &descriptor),
      poll_interval_ms_(kDefaultPollIntervalMs),
      task_runner_(task_runner),
      writer_(std::move(writer)),
      weak_factory_(this) {
  base::ignore_result(cfg);  // The data source doesn't need any config yet.
}

LinuxCpuCurrFrequencySysfsDataSource::~LinuxCpuCurrFrequencySysfsDataSource() =
    default;

void LinuxCpuCurrFrequencySysfsDataSource::Start() {
  Tick();
}

void LinuxCpuCurrFrequencySysfsDataSource::Tick() {
  // Post next task.
  auto now_ms = base::GetWallTimeMs().count();
  auto weak_this = weak_factory_.GetWeakPtr();
  task_runner_->PostDelayedTask(
      [weak_this] {
        if (weak_this)
          weak_this->Tick();
      },
      poll_interval_ms_ - static_cast<uint32_t>(now_ms % poll_interval_ms_));

  WriteCpuCurrFrequencyCounters();
}

base::Optional<uint32_t>
LinuxCpuCurrFrequencySysfsDataSource::GetScalingCurFrequency(size_t cpu_index) {
  return ReadFileAsUInt32(cpu_dir_path + "/cpu" + std::to_string(cpu_index) +
                          "/cpufreq/scaling_cur_freq");
}

void LinuxCpuCurrFrequencySysfsDataSource::WriteCpuCurrFrequencyCounters() {
  auto packet = writer_->NewTracePacket();
  packet->set_timestamp(static_cast<uint64_t>(base::GetBootTimeNs().count()));

  base::ScopedDir cpu_dir(opendir(cpu_dir_path.c_str()));
  if (!cpu_dir) {
    PERFETTO_PLOG("Failed to opendir(%s)", cpu_dir_path.c_str());
    return;
  }
  // Accumulate cpu and freqs into a set to ensure stable order.
  while (struct dirent* dir_ent = readdir(*cpu_dir)) {
    if (dir_ent->d_type != DT_DIR)
      continue;
    std::string dir_name(dir_ent->d_name);
    if (!base::StartsWith(dir_name, "cpu"))
      continue;
    auto maybe_cpu_index =
        base::StringToUInt32(base::StripPrefix(dir_name, "cpu"));
    // There are some directories (cpufreq, cpuidle) which should be skipped.
    if (!maybe_cpu_index.has_value())
      continue;
    auto* cpu_curr_frequency_proto = packet->set_cpu_curr_frequency();
    auto* scaling_cur_frequency_proto =
        cpu_curr_frequency_proto->add_scaling_cur_frequency();
    uint32_t cpu_index = maybe_cpu_index.value();
    scaling_cur_frequency_proto->set_cpu_id(cpu_index);
    auto value = GetScalingCurFrequency(cpu_index);
    if (value)
      scaling_cur_frequency_proto->set_state(*value);
  }
}

void LinuxCpuCurrFrequencySysfsDataSource::Flush(
    FlushRequestID,
    std::function<void()> callback) {
  writer_->Flush(callback);
}

}  // namespace perfetto
