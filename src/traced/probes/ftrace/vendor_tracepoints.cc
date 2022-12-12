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

#include "src/traced/probes/ftrace/vendor_tracepoints.h"

#include <errno.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/file_utils.h"
#include "perfetto/ext/base/scoped_file.h"
#include "src/traced/probes/ftrace/atrace_hal_wrapper.h"
#include "src/traced/probes/ftrace/ftrace_procfs.h"
#include "src/traced/probes/ftrace/proto_translation_table.h"

namespace perfetto {
namespace vendor_tracepoints {
namespace {

std::vector<GroupAndName> DiscoverTracepoints(AtraceHalWrapper* hal,
                                              FtraceProcfs* ftrace,
                                              const std::string& category) {
  ftrace->DisableAllEvents();
  hal->EnableCategories({category});

  std::vector<GroupAndName> events;
  for (const std::string& group_name : ftrace->ReadEnabledEvents()) {
    size_t pos = group_name.find('/');
    PERFETTO_CHECK(pos != std::string::npos);
    events.push_back(
        GroupAndName(group_name.substr(0, pos), group_name.substr(pos + 1)));
  }

  hal->DisableAllCategories();
  ftrace->DisableAllEvents();
  return events;
}

base::Status ParseEventPath(base::StringView path,
                            std::vector<GroupAndName>* category) {
  while (!path.empty() && (path.at(0) == ' ' || path.at(0) == '\t')) {
    path = path.substr(1);
  }
  size_t pos = path.find('/');
  if (pos == path.npos) {
    return base::ErrStatus("Ftrace event path not in group/event format");
  }
  base::StringView group = path.substr(0, pos);
  if (group.empty()) {
    return base::ErrStatus("Ftrace event path group is empty");
  }
  base::StringView name = path.substr(pos + 1);
  pos = name.find('/');
  if (pos != name.npos) {
    return base::ErrStatus("Ftrace event path has extra / in event name");
  }
  if (name.empty()) {
    return base::ErrStatus("Ftrace event name empty");
  }

  category->push_back(GroupAndName(group.ToStdString(), name.ToStdString()));
  return base::OkStatus();
}

}  // namespace

std::map<std::string, std::vector<GroupAndName>>
DiscoverVendorTracepointsWithHal(AtraceHalWrapper* hal, FtraceProcfs* ftrace) {
  std::map<std::string, std::vector<GroupAndName>> results;
  for (const auto& category : hal->ListCategories()) {
    results.emplace(category, DiscoverTracepoints(hal, ftrace, category));
  }
  return results;
}

base::Status DiscoverVendorTracepointsWithFile(
    const std::string& vendor_atrace_categories_path,
    std::map<std::string, std::vector<GroupAndName>>* categories_map) {
  base::ScopedFstream f =
      base::OpenFstream(vendor_atrace_categories_path.c_str(), "r");
  if (!f) {
    return base::ErrStatus("Cannot read vendor atrace file: %s (errno: %d, %s)",
                           vendor_atrace_categories_path.c_str(), errno,
                           strerror(errno));
  }
  std::vector<GroupAndName>* category = nullptr;
  char* linebuf = nullptr;
  size_t linesize = 0;
  for (;;) {
    ssize_t size = getline(&linebuf, &linesize, f.get());
    if (size == -1) {
      free(linebuf);
      break;
    }
    base::StringView line(linebuf, static_cast<size_t>(size));
    if (line.EndsWith("\n")) {
      line = line.substr(0, line.size() - 1);
    }
    if (line.empty()) {
      continue;
    }
    char firstchar = line.at(0);
    if (firstchar == '\t' || firstchar == ' ') {
      // The line begins with a whitespace. It should contain an ftrace event
      // path, part of a previously defined category.
      if (category == nullptr) {
        free(linebuf);
        return base::ErrStatus(
            "Ftrace event path before category. Malformed vendor atrace file");
      }
      base::StringView path = line.substr(1);
      base::Status status = ParseEventPath(path, category);
      if (!status.ok()) {
        free(linebuf);
        return status;
      }
    } else {
      // The line doesn't begin with a whitespace. Start a new category.
      category = &(*categories_map)[line.ToStdString()];
    }
  }
  return base::OkStatus();
}

}  // namespace vendor_tracepoints
}  // namespace perfetto
