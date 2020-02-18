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

#include "src/traced/probes/ftrace/discover_vendor_tracepoints.h"

#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/traced/probes/ftrace/atrace_wrapper.h"

namespace perfetto {

// Expected format is:
//       view - View System
//    webview - WebView
//        gfx - Graphics (HAL)
std::vector<std::string> ParseAtraceList(const std::string& input) {
  std::vector<std::string> vendor_hals;
  base::StringSplitter ss(input, '\n');
  while (ss.Next()) {
    std::string line(ss.cur_token());
    size_t dash_position = line.find('-');
    if (dash_position == std::string::npos)
      continue;
    std::string left = line.substr(0, dash_position);
    std::string right = line.substr(dash_position);
    if (!base::Contains(right, "(HAL)"))
      continue;
    left.erase(std::remove(left.begin(), left.end(), ' '), left.end());
    vendor_hals.push_back(left);
  }
  return vendor_hals;
}

std::vector<std::string> GetVendorCategories() {
  std::string s;
  if (RunAtraceWithOutput({"atrace", "--list"}, &s)) {
    return ParseAtraceList(s);
  } else {
    return {};
  }
}

std::vector<GroupAndName> DiscoverTracepoints(FtraceProcfs* ftrace,
                                              const std::string& category) {
  ftrace->DisableAllEvents();
  RunAtrace({"atrace", "--async_start", category});

  std::vector<GroupAndName> events;
  for (const std::string& group_name : ftrace->ReadEnabledEvents()) {
    size_t pos = group_name.find('/');
    PERFETTO_CHECK(pos != std::string::npos);
    events.push_back(
        GroupAndName(group_name.substr(0, pos), group_name.substr(pos + 1)));
  }

  RunAtrace({"atrace", "--async_stop"});
  ftrace->DisableAllEvents();
  return events;
}

std::map<std::string, std::vector<GroupAndName>> DiscoverManyTracepoints(
    FtraceProcfs* ftrace,
    const std::vector<std::string>& categories) {
  std::map<std::string, std::vector<GroupAndName>> results;
  for (const auto& category : categories) {
    results.emplace(category, DiscoverTracepoints(ftrace, category));
  }
  return results;
}

}  // namespace perfetto
