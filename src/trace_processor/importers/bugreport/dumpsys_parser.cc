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

#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/bugreport/dumpsys_parser.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/proto/async_track_set_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/common/android_log_constants.pbzero.h"
#include "protos/perfetto/common/builtin_clock.pbzero.h"

#include <chrono>
#include <regex>

namespace perfetto {
namespace trace_processor {

enum AndroidDumpsysPriority {
  NORMAL = 0,
  HIGH = 1,
  CRITICAL = 2,
};

DumpsysParser::DumpsysParser(TraceProcessorContext* context)
    : context_(context) {}

bool DumpsysParser::CanParse(const std::string& filename) {
  // Theoretically we shoud look at main_entry.txt to figure out the name of the main bugreport file.
  return base::Contains(filename, "bugreport-");
}

void DumpsysParser::Parse(const std::string&,
                          const std::vector<uint8_t>& data) {
  base::StringView contents(reinterpret_cast<const char*>(data.data()),
                            data.size());
  size_t pos = 0;
  std::regex name_regex(R"(DUMP OF SERVICE (.*):)");
  while ((pos = contents.find("DUMP OF SERVICE", pos)) !=
         base::StringView::npos) {
    size_t line_end = contents.find('\n', pos);
    if (line_end == base::StringView::npos) {
      // If we can't find a new line, then there's nothing left anyways.
      break;
    }
    base::StringView line = contents.substr(pos, line_end - pos);

    // Move pos to the end of the start line so we don't see this entry on the
    // next loop, even if any future parsing fails
    pos = line_end;

    // Get service name
    std::cmatch pieces_match;
    base::StringView name;
    if (std::regex_search(line.begin(), line.end(), pieces_match, name_regex)) {
      auto size =
          static_cast<size_t>(pieces_match[1].second - pieces_match[1].first);
      name = base::StringView(pieces_match[1].first, size);
    } else {
      PERFETTO_ELOG("Failed to parse name from line.");
      continue;
    }

    // Extract priority from name if it exists
    AndroidDumpsysPriority prio = AndroidDumpsysPriority::NORMAL;
    if (name.StartsWith("CRITICAL")) {
      name = name.substr(9);
      prio = AndroidDumpsysPriority::CRITICAL;
    } else if (name.StartsWith("HIGH")) {
      name = name.substr(5);
      prio = AndroidDumpsysPriority::HIGH;
    }

    // Find end of dumpsys line
    std::string end_line_needle =
        std::string("was the duration of dumpsys ").append(name.data(), name.size());
    size_t needle_pos = contents.find(base::StringView(end_line_needle), pos);
    if (needle_pos == base::StringView::npos) {
      continue;
    }

    size_t end_pos = contents.find('\n', needle_pos);
    auto dumpsys = contents.substr(line_end + 1, end_pos - line_end - 1);

    auto name_id = context_->storage->InternString(name);
    auto dumpsys_id = context_->storage->InternString(dumpsys);
    context_->storage->mutable_android_dumpsys_table()->Insert({
            name_id, prio, dumpsys_id
    });
  }
}

}  // namespace trace_processor
}  // namespace perfetto
