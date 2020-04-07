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

#include "src/traced/probes/common/cpu_freq_info.h"

#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"

namespace perfetto {

CpuFreqInfo::~CpuFreqInfo() = default;

void CpuFreqInfo::Initialize() {
  base::ScopedDir cpu_dir = OpenCpuDir();
  if (!cpu_dir)
    return;
  while (struct dirent* dir_ent = readdir(*cpu_dir)) {
    if (dir_ent->d_type != DT_DIR)
      continue;
    std::string dir_name(dir_ent->d_name);
    if (!base::StartsWith(dir_name, "cpu"))
      continue;
    auto maybe_cpu_index =
        base::StringToUInt32(base::StripPrefix(dir_name, "cpu"));
    if (!maybe_cpu_index.has_value())
      continue;
    std::vector<uint32_t> frequencies = {};
    std::string sys_cpu_frequencies =
        ReadFile("/sys/devices/system/cpu/cpu" +
                 std::to_string(maybe_cpu_index.value()) +
                 "/cpufreq/scaling_available_frequencies");
    base::StringSplitter entries(sys_cpu_frequencies, ' ');
    while (entries.Next()) {
      auto frequency = base::StringToUInt32(entries.cur_token());
      if (frequency.has_value())
        frequencies.push_back(frequency.value());
    }
    frequencies_.push_back(std::move(frequencies));
  }
}

base::ScopedDir CpuFreqInfo::OpenCpuDir() {
  base::ScopedDir proc_dir(opendir("/sys/devices/system/cpu"));
  if (!proc_dir)
    PERFETTO_PLOG("Failed to opendir(/sys/devices/system/cpu)");
  return proc_dir;
}

uint32_t CpuFreqInfo::GetCpuCount() {
  return static_cast<uint32_t>(frequencies_.size());
}

std::vector<uint32_t> CpuFreqInfo::GetFreqs(uint32_t cpu) {
  if (cpu < frequencies_.size())
    return frequencies_[cpu];
  PERFETTO_PLOG("No frequencies for cpu%d.", cpu);
  return {};
}

uint32_t CpuFreqInfo::GetCpuFreqIndex(uint32_t cpu, uint32_t freq) {
  if (cpu < frequencies_.size()) {
    uint32_t index = 0;
    for (uint32_t i = 0; i < cpu; i++)
      index += frequencies_[i].size();
    for (uint32_t i = 0; i < frequencies_[cpu].size(); i++) {
      if (frequencies_[cpu][i] == freq)
        return index + i + 1;
    }
    PERFETTO_PLOG("Unknown frequency %d for cpu%d.", freq, cpu);
  }
  PERFETTO_PLOG("No frequency for cpu%d.", cpu);
  return 0;
}

std::string CpuFreqInfo::ReadFile(std::string path) {
  std::string contents;
  if (!base::ReadFile(path, &contents))
    return "";
  return contents;
}

}  // namespace perfetto
