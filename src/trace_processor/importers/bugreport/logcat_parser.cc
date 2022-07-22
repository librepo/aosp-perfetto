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

#include "src/trace_processor/importers/bugreport/logcat_parser.h"
#include "perfetto/ext/base/string_utils.h"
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

using protos::pbzero::AndroidLogPriority;

LogcatParser::LogcatParser(TraceProcessorContext* context)
    : context_(context) {}

bool LogcatParser::CanParse(const std::string& filename) {
  // Only use some of the persistent logcat entries -- parsing them is somewhat
  // slow and so going through all of them takes quite awhile.
  return base::Contains(filename, "logcat");
}

static int64_t timestamp_to_nanos(std::string dt) {
  auto now = std::chrono::system_clock::now();
  std::time_t now_c = std::chrono::system_clock::to_time_t(now);
  struct tm* now_t = std::localtime(&now_c);
  auto current_year = now_t->tm_year;
  auto current_month = now_t->tm_mon;

  struct tm tm;
  memset(&tm, 0, sizeof(tm));
  // Example datetime string: 05-29 11:54:14.330995
  const char* frac = strptime(dt.c_str(), "%m-%d %T", &tm);

  // The log format doesn't contain a year, so assume the bugreport is recent.
  // If it's from a month later than it is now, however, then assume it's from
  // the prior year (e.g. if it's January and the bugreport is from December,
  // then it's probably December of last year).
  if (current_month < tm.tm_mon) {
    current_year -= 1;
  }
  tm.tm_year = current_year;

  std::chrono::duration<double> partial_sec(0.0);
  if (*frac) {
    std::string frac_str = "0" + std::string(frac);
    partial_sec = std::chrono::duration<double>(
        base::StringToDouble(frac_str).value_or(0));
  }
  auto time_sec = std::chrono::seconds(timegm(&tm));
  return std::chrono::duration_cast<std::chrono::nanoseconds>(time_sec +
                                                              partial_sec)
      .count();
}

void LogcatParser::Parse(const std::string& filename,
                         const std::vector<uint8_t>& data) {
  std::string contents(reinterpret_cast<const char*>(data.data()), data.size());
  auto lines = base::SplitString(contents, "\n");
  const std::regex lineRegex(
      "([\\S]+)"  // Date
      "[\\s]+"
      "([\\S]+)"  // Time
      "[\\s]+"
      "([\\S]+)"  // PID
      "[\\s]+"
      "([\\S]+)"  // TID
      "[\\s]+"
      "([\\S]+)"  // Log level
      "[\\s]+"
      "([\\S]+)"  // Log tag
      "[\\s]*:"
      "[\\s]+"
      "(.*)"  // Actual log message
      ,
      std::regex_constants::syntax_option_type::optimize |
          std::regex_constants::syntax_option_type::ECMAScript);

  for (const auto& line : lines) {
    if (base::StartsWith(line, "---") || line.empty()) {
      continue;
    }

    std::smatch pieces_match;
    if (std::regex_match(line, pieces_match, lineRegex)) {
      std::string date = pieces_match[1].str();
      std::string time = pieces_match[2].str();
      // TODO: handle parsing errors
      uint32_t pid = base::StringToUInt32(pieces_match[3].str()).value_or(0);
      uint32_t tid = base::StringToUInt32(pieces_match[4].str()).value_or(0);
      std::string level = pieces_match[5].str();
      std::string tag = pieces_match[6].str();
      std::string sub_tag = pieces_match[7].str();
      std::string msg = pieces_match[7].str();

      auto ts = timestamp_to_nanos(date + " " + time);

      UniquePid utid =
          tid ? context_->process_tracker->UpdateThread(tid, pid) : 0;
      int64_t trace_time =
          context_->clock_tracker
              ->ToTraceTime(protos::pbzero::BUILTIN_CLOCK_REALTIME, ts)
              .value();
      StringId tag_id = context_->storage->InternString(base::StringView(tag));
      StringId msg_id = context_->storage->InternString(base::StringView(msg));
      context_->storage->mutable_android_log_table()->Insert(
          {trace_time, utid, AndroidLogPriority::PRIO_INFO, tag_id, msg_id});
    } else {
      // TODO: Fixup kernel logs that are currently failing parsing
      PERFETTO_DLOG("%s: Failed to parse log line: '%s'", filename.c_str(),
                    line.c_str());
    }
  }
}

}  // namespace trace_processor
}  // namespace perfetto
