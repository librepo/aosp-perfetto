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

#ifndef SRC_TRACED_PROBES_COMMON_LINUX_CPU_CURR_FREQUENCY_SYSFS_DATA_SOURCE_H_
#define SRC_TRACED_PROBES_COMMON_LINUX_CPU_CURR_FREQUENCY_SYSFS_DATA_SOURCE_H_

#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/weak_ptr.h"
#include "perfetto/tracing/core/data_source_config.h"
#include "src/traced/probes/probes_data_source.h"

namespace perfetto {
class TraceWriter;

namespace base {
class TaskRunner;
}

class LinuxCpuCurrFrequencySysfsDataSource : public ProbesDataSource {
 public:
  static const ProbesDataSource::Descriptor descriptor;

  LinuxCpuCurrFrequencySysfsDataSource(DataSourceConfig,
                                       base::TaskRunner*,
                                       TracingSessionID,
                                       std::unique_ptr<TraceWriter> writer);

  ~LinuxCpuCurrFrequencySysfsDataSource() override;

  base::WeakPtr<LinuxCpuCurrFrequencySysfsDataSource> GetWeakPtr() const;

  // ProbesDataSource implementation.
  void Start() override;
  void Flush(FlushRequestID, std::function<void()> callback) override;
  // Use the default ClearIncrementalState() implementation: this data source
  // doesn't have any incremental state.

 private:
  void Tick();
  base::Optional<uint32_t> GetScalingCurFrequency(size_t cpu_idx);
  void WriteCpuCurrFrequencyCounters();

  std::string cpu_dir_path = std::string("/sys/devices/system/cpu");
  uint32_t poll_interval_ms_ = 0;

  base::TaskRunner* const task_runner_;
  std::unique_ptr<TraceWriter> writer_;
  base::WeakPtrFactory<LinuxCpuCurrFrequencySysfsDataSource>
      weak_factory_;  // Keep last.
};

}  // namespace perfetto

#endif  // SRC_TRACED_PROBES_COMMON_LINUX_CPU_CURR_FREQUENCY_SYSFS_DATA_SOURCE_H_
