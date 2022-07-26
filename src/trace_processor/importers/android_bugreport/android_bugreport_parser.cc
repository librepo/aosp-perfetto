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

#include <time.h>
#include <string.h>

#include <algorithm>
#include <regex>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/zip_reader.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"

namespace perfetto {
namespace trace_processor {

namespace {}  // namespace

AndroidBugreportParser::AndroidBugreportParser(TraceProcessorContext* ctx)
    : context_(ctx), zip_reader_(new util::ZipReader()) {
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
  std::vector<std::pair<uint64_t /*timestamp*/, std::string>> ts_lines;

  auto process_lines_callback = [&](std::vector<base::StringView> lines) {
    this->ParseLogcatLinesBatchInto(std::move(lines), &ts_lines);
  };
  for (const auto& kv : log_paths) {
    util::ZipFile* zf = zip_reader_->Lookup(kv.second);
    zf->DecompressLines(process_lines_callback);
  }

  // At this point `ts_lines` contains the timestamp-ordered lines.
  std::sort(ts_lines.begin(), ts_lines.end());
  int n =0;
  for (auto& it : ts_lines) {
    std::string& line = it.second;
    base::StringSplitter ss(&line[0], line.size() + 1, ' ');
    ss.Next();
    uint32_t pid = base::CStringToUInt32(ss.cur_token()).value_or(0);
    ss.Next();
    uint32_t tid = base::CStringToUInt32(ss.cur_token()).value_or(0);
    ss.Next();
    char level = *ss.cur_token();
    if (pid || tid || level)
      n++;
    char* cat_and_msg = ss.cur_token() + ss.cur_token_size()+1;
    char* sep = strstr(cat_and_msg, ": ");
    if (!sep)
      continue;
    size_t sepz = static_cast<size_t>(sep - cat_and_msg);
    std::string cat(cat_and_msg, sepz);
    std::string msg(cat_and_msg + sepz + 2);

    if (pid == 2)
    PERFETTO_LOG("%u %u %c |%s| ||%s||", pid, tid, level,
                 cat.c_str(), msg.c_str());
  }
  PERFETTO_LOG("%d",n); // DNS

  // context_->storage->android_log_table()
}

void AndroidBugreportParser::ParseLogcatLinesBatchInto(
    std::vector<base::StringView> lines,
    TimestampedLogcatVector* ts_lines) {
  for (auto line : lines) {
    int month = 0, day = 0, h = 0, m = 0, s = 0, us=0, pid=0, tid=0;
    char level;
    // TODO missing \0.
    int r =
        sscanf(line.data(), "%d-%d %d:%d:%d.%d %d %d %c", &month, &day, &h, &m, &s, &us, &pid, &tid, &level);
    if (r != 9) {
      if (!line.StartsWith("---------"))
        PERFETTO_ELOG("%s", line.ToStdString().c_str());
      continue;
    }

    struct tm tms {};
    tms.tm_year = 2022 - 1900;  // TODO(primiano): infer from BR. DNS
    tms.tm_mon = month - 1;     // tm_mon wants 0..11, but logcat is 1..12.
    tms.tm_mday = day;
    tms.tm_hour = h;
    tms.tm_min = m;
    tms.tm_sec = static_cast<int>(ceil(s));

    time_t secs = mktime(&tms);
    uint64_t ns = uint64_t(secs) * 1000ull * 1000ull * 1000ull;
    ns += static_cast<uint64_t>(us) * 1000ull;

    size_t space_pos = 0;
    for (size_t i = 6; i < line.size(); i++) {
      const char c = line.at(i);
      if (space_pos == 0 && c != ' ')
        continue;
      if (c == ' ') {
        space_pos = i;
        continue;
      }
      break;
    }
    ts_lines->emplace_back(ns, line.substr(space_pos + 1).ToStdString());
  }
}

}  // namespace trace_processor
}  // namespace perfetto
