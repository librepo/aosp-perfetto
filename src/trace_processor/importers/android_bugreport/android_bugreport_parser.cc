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

#include "src/trace_processor/importers/android_bugreport/android_bugreport_parser.h"

#include <string.h>
#include <time.h>

#include <algorithm>
#include <regex>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/optional.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/common/track_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "src/trace_processor/util/zip_reader.h"

#include "protos/perfetto/common/android_log_constants.pbzero.h"
#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/trace/android/android_log.pbzero.h"

namespace perfetto {
namespace trace_processor {

namespace {

inline bool is_digit(char c) {
  return c >= '0' && c <= '9';
}

// Reads a base-10 number and advances the passed StringView beyond the *last*
// instance of `sep`. Example:
// Input:  it="1234   bar".
// Output: it="bar", ret=1234.
base::Optional<int> ReadNumAndAdvance(base::StringView* it, char sep) {
  int num = 0;
  bool sep_found = false;
  size_t next_it = 0;
  for (size_t i = 0; i < it->size(); i++) {
    char c = it->at(i);
    if (c == sep) {
      next_it = i + 1;
      sep_found = true;
      continue;
    }
    if (sep_found)
      break;
    if (is_digit(c)) {
      num = num * 10 + static_cast<int>(c - '0');
      continue;
    }
    break;  // Some other character.
  }
  if (sep_found) {
    *it = it->substr(next_it);
    return num;
  }
  return base::nullopt;
}

}  // namespace

AndroidBugreportParser::AndroidBugreportParser(TraceProcessorContext* ctx)
    : context_(ctx), zip_reader_(new util::ZipReader()) {
  // All logs in Android bugreports use wall time (which creates problems
  // in case of early boot events before NTP kicks in, which get emitted as
  // 1970), but that is the state of affairs.
  context_->clock_tracker->SetTraceTimeClock(
      protos::pbzero::BUILTIN_CLOCK_REALTIME);
}

AndroidBugreportParser::~AndroidBugreportParser() = default;

util::Status AndroidBugreportParser::Parse(TraceBlobView tbv) {
  return zip_reader_->Parse(tbv.data(), tbv.size());
}

void AndroidBugreportParser::NotifyEndOfFile() {
  ParseLogcat();
}

void AndroidBugreportParser::ParseLogcat() {
  // List logcat files in reverse timestamp order (old to most recent).
  // This is to ease the job of the line-base std::sort, giving an input which
  // is mostly sorted. Unfortunately logcat is not strongly ordered, some events
  // (e.g. kernel messages) are known to break file vs timestamp ordering.
  std::vector<std::pair<uint64_t, std::string>> log_paths;
  for (const util::ZipFile& zf : zip_reader_->files()) {
    if (base::StartsWith(zf.name(), "FS/data/misc/logd/logcat") &&
        !base::EndsWith(zf.name(), "logcat.id")) {
      log_paths.emplace_back(std::make_pair(zf.GetDatetime(), zf.name()));
    }
  }
  std::sort(log_paths.begin(), log_paths.end());

  // Now process all lines in the sorted list of files.
  std::vector<LogEvent> log_events;

  auto process_lines_callback = [&](std::vector<base::StringView> lines) {
    this->ParseLogcatLinesBatchInto(std::move(lines), &log_events);
  };
  for (const auto& kv : log_paths) {
    util::ZipFile* zf = zip_reader_->Lookup(kv.second);
    zf->DecompressLines(process_lines_callback);
  }

  // At this point `ts_lines` contains the timestamp-ordered lines.
  std::sort(log_events.begin(), log_events.end());
  InsertSortedEventsIntoLogsTable(std::move(log_events));
}

// Parses a bunch of logcat lines and appends broken down events into
// `log_events`.
void AndroidBugreportParser::ParseLogcatLinesBatchInto(
    std::vector<base::StringView> lines,
    std::vector<LogEvent>* log_events) {
  int parse_failures = 0;
  for (auto line : lines) {
    if (line.size() < 32) {
      // These are markers like "--------- switch to radio" which we ignore.
      // The smallest valid logcat line has 32 chars, as follows:
      // 06-24 16:24:22.895973  2989 17716 D :
      continue;
    }

    base::StringView it = line;
    // 06-24 16:24:23.441532 23153 23153 I wm_on_stop_called: message ...
    base::Optional<int> month = ReadNumAndAdvance(&it, '-');
    base::Optional<int> day = ReadNumAndAdvance(&it, ' ');
    base::Optional<int> hour = ReadNumAndAdvance(&it, ':');
    base::Optional<int> minute = ReadNumAndAdvance(&it, ':');
    base::Optional<int> sec = ReadNumAndAdvance(&it, '.');
    base::Optional<int> subsec = ReadNumAndAdvance(&it, ' ');
    base::Optional<int> pid = ReadNumAndAdvance(&it, ' ');
    base::Optional<int> tid = ReadNumAndAdvance(&it, ' ');

    if (!month || !day || !hour || !minute || !sec || !subsec || !pid || !tid) {
      ++parse_failures;
      continue;
    }

    if (it.size() < 4 || it.at(1) != ' ') {
      ++parse_failures;
      continue;
    }

    char level = it.at(0);
    it = it.substr(2);

    // Find the ': ' that defines the boundary between the tag and message.
    // We can't just look for ':' because various HALs emit tags with a ':'.'
    base::StringView cat;
    for (size_t i = 0; i < it.size() - 1; ++i) {
      if (it.at(i) == ':' && it.at(i + 1) == ' ') {
        cat = it.substr(0, i);
        it = it.substr(i + 2);
        break;
      }
    }

    if (cat.empty()) {
      ++parse_failures;
      continue;
    }

    base::StringView msg = it;  // Any leftover is the log message.

    struct tm tms {};
    tms.tm_year = 2022 - 1900;  // TODO(primiano): infer from BR. DNS
    tms.tm_mon = *month - 1;    // tm_mon wants 0..11, but logcat is 1..12.
    tms.tm_mday = *day;
    tms.tm_hour = *hour;
    tms.tm_min = *minute;
    tms.tm_sec = *sec;
    time_t secs = timegm(&tms);
    int64_t ns = static_cast<int64_t>(secs) * 1000000000ll;

    // TODO us is not always us. DNS
    ns += static_cast<int64_t>(*subsec) * 1000ll;

    log_events->emplace_back(LogEvent{ns, static_cast<uint32_t>(*pid),
                                      static_cast<uint32_t>(*tid), level,
                                      context_->storage->InternString(cat),
                                      context_->storage->InternString(msg)});
  }
  context_->storage->IncrementStats(stats::android_log_num_failed,
                                    parse_failures);
}

void AndroidBugreportParser::InsertSortedEventsIntoLogsTable(
    std::vector<LogEvent> log_events) {
  for (auto& e : log_events) {
    uint32_t prio;
    if ('V' == e.level) {
      prio = protos::pbzero::AndroidLogPriority::PRIO_VERBOSE;
    } else if ('D' == e.level) {
      prio = protos::pbzero::AndroidLogPriority::PRIO_DEBUG;
    } else if ('I' == e.level) {
      prio = protos::pbzero::AndroidLogPriority::PRIO_INFO;
    } else if ('W' == e.level) {
      prio = protos::pbzero::AndroidLogPriority::PRIO_WARN;
    } else if ('E' == e.level) {
      prio = protos::pbzero::AndroidLogPriority::PRIO_ERROR;
    } else if ('F' == e.level) {
      prio = protos::pbzero::AndroidLogPriority::PRIO_FATAL;
    } else {
      prio = protos::pbzero::AndroidLogPriority::PRIO_UNSPECIFIED;
    }
    UniquePid utid = context_->process_tracker->UpdateThread(e.tid, e.pid);
    context_->storage->mutable_android_log_table()->Insert(
        {e.ts, utid, prio, e.tag, e.msg});
  }
}

}  // namespace trace_processor
}  // namespace perfetto
