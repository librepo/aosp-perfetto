/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "src/traced/probes/system_info/system_info_data_source.h"

#include "perfetto/base/time.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"

#include "protos/perfetto/trace/system_info/cpu_info.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"

namespace perfetto {

namespace {

std::string GetDefaultProcessor(const std::string& proc_cpu_info) {
  if (proc_cpu_info.find("Processor") == std::string::npos)
    return "unknown";
  auto first_character_index = proc_cpu_info.find(':') + 2;
  auto newline_index = proc_cpu_info.find('\n', first_character_index);
  return proc_cpu_info.substr(first_character_index,
                              newline_index - first_character_index);
}

}  // namespace

// static
const ProbesDataSource::Descriptor SystemInfoDataSource::descriptor = {
    /* name */ "linux.system_info",
    /* flags */ Descriptor::kFlagsNone,
};

SystemInfoDataSource::SystemInfoDataSource(TracingSessionID session_id,
                                           std::unique_ptr<TraceWriter> writer)
    : ProbesDataSource(session_id, &descriptor), writer_(std::move(writer)) {}

void SystemInfoDataSource::Start() {
  auto packet = writer_->NewTracePacket();
  packet->set_timestamp(static_cast<uint64_t>(base::GetBootTimeNs().count()));

  auto* cpu_info = packet->set_cpu_info();

  std::string processor_keyword = "processor\t";
  std::string proc_cpu_info = ReadCpuInfo();
  std::string default_processor = GetDefaultProcessor(proc_cpu_info);
  int32_t cpu_index = 0;
  for (size_t offset = proc_cpu_info.find(processor_keyword);
       offset != std::string::npos;
       offset = proc_cpu_info.find(processor_keyword,
                                   offset + processor_keyword.length())) {
    auto* cpu = cpu_info->add_cpus();
    cpu->set_processor(default_processor);
    std::string sys_cpu_frequencies = ReadCpuFrequencies(cpu_index);
    base::StringSplitter frequencies(&sys_cpu_frequencies[0],
                                     sys_cpu_frequencies.size(), ' ');
    while (frequencies.Next()) {
      cpu->add_frequencies(static_cast<uint32_t>(
          base::StringToUInt32(frequencies.cur_token()).value()));
    }
    cpu_index++;
  }
}

void SystemInfoDataSource::Flush(FlushRequestID,
                                 std::function<void()> callback) {
  writer_->Flush(callback);
}

std::string SystemInfoDataSource::ReadCpuInfo() {
  std::string contents;
  if (!base::ReadFile("/proc/cpuinfo", &contents))
    return "";
  return contents;
}

std::string SystemInfoDataSource::ReadCpuFrequencies(int32_t cpu_index) {
  std::string contents;
  if (!base::ReadFile("/sys/devices/system/cpu/cpu" +
                          std::to_string(cpu_index) +
                          "/cpufreq/scaling_available_frequencies",
                      &contents))
    return "";
  return contents;
}

}  // namespace perfetto
