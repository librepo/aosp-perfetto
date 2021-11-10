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

#include "src/traced/probes/ftrace/ftrace_config_compat.h"

namespace perfetto {

// static
std::unique_ptr<FtraceConfigCompat> FtraceConfigCompat::Create() {
  std::unique_ptr<FtraceProcfs> ftrace_procfs =
      FtraceProcfs::CreateGuessingMountPoint();

  if (!ftrace_procfs)
    return nullptr;

  return std::unique_ptr<FtraceConfigCompat>(
      new FtraceConfigCompat(std::move(ftrace_procfs)));
}

FtraceConfigCompat::FtraceConfigCompat(
    std::unique_ptr<FtraceProcfs> ftrace_procfs)
    : ftrace_procfs_(std::move(ftrace_procfs)) {}

void FtraceConfigCompat::UpdateConfig(FtraceConfig& config) {
  for (auto& event : *(config.mutable_ftrace_events())) {
    if (event == "kmem/rss_stat") {
      if (config.throttle_rss_stat() && SupportsRssStatThrottled())
        event = "synthetic/rss_stat_throttled";
    }
  }
}

bool FtraceConfigCompat::SupportsRssStatThrottled() {
  const auto trigger_info =
      ftrace_procfs_->ReadEventTrigger("kmem", "rss_stat");

  return trigger_info.find("rss_stat_throttled") != std::string::npos;
}

}  // namespace perfetto
