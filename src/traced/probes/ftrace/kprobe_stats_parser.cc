/*
 * Copyright (C) 2024 The Android Open Source Project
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

#include <sstream>

#include "perfetto/ext/base/string_splitter.h"
#include "src/traced/probes/ftrace/ftrace_procfs.h"
#include "src/traced/probes/ftrace/ftrace_stats.h"

namespace perfetto {

bool DumpKprobeStats(FtraceProcfs* ftrace, FtraceStats* ftrace_stats) {
  std::string text = ftrace->ReadKprobeStats();
  if (text.empty()) {
    return false;
  }

  base::StringSplitter splitter(std::move(text), '\n');
  while (splitter.Next()) {
    std::stringstream ss(splitter.cur_token());
    std::string event;
    int64_t hits;
    int64_t misses;
    ss >> event >> hits >> misses;
    ftrace_stats->kprobe_stats.hits += hits;
    ftrace_stats->kprobe_stats.misses += misses;
  }
  return true;
}

}  // namespace perfetto
