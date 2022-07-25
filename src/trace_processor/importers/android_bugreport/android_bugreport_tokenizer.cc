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

#include "src/trace_processor/importers/android_bugreport/android_bugreport_tokenizer.h"

#include <algorithm>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/clock_tracker.h"
#include "src/trace_processor/types/trace_processor_context.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"

namespace perfetto {
namespace trace_processor {

namespace {}  // namespace

AndroidBugreportTokenizer::AndroidBugreportTokenizer(TraceProcessorContext* ctx)
    : context_(ctx) {
  context_->clock_tracker->SetTraceTimeClock(
      protos::pbzero::BUILTIN_CLOCK_REALTIME);
}

AndroidBugreportTokenizer::~AndroidBugreportTokenizer() = default;

util::Status AndroidBugreportTokenizer::Parse(TraceBlobView tbv) {
  return zip_reader_.Parse(tbv.data(), tbv.size());
}

void AndroidBugreportTokenizer::NotifyEndOfFile() {
  // List logcat files in reverse timestamp order (old to most recent).
  std::vector<std::pair<uint64_t, std::string>> log_paths;
  for (const util::ZipFile& zf : zip_reader_.files()) {
    if (base::StartsWith(zf.name(), "FS/data/misc/logd/logcat") &&
        !base::EndsWith(zf.name(), "logcat.id")) {
      log_paths.emplace_back(std::make_pair(zf.GetDatetime(), zf.name()));
    }
  }
  std::sort(log_paths.begin(), log_paths.end());
  auto callback = [this](std::vector<base::StringView> lines) {
    this->TokenizeLogcatLines(std::move(lines));
  };
  for (const auto& kv : log_paths) {
    util::ZipFile* zf = zip_reader_.Lookup(kv.second);
    PERFETTO_DCHECK(zf);
    zf->DecompressLines(callback);
  }
}

void AndroidBugreportTokenizer::TokenizeLogcatLines(
    std::vector<base::StringView> lines) {
  std::vector<std::pair<uint64_t /*timestamp*/, std::string>> ts_lines;

  for (auto line : lines) {
    uint32_t month = 0, day = 0, h = 0, m = 0, s = 0, us = 0;
    // TODO missing \0.
    int r =
        sscanf(line.data(), "%u-%u %u:%u:%u.%u", &month, &day, &h, &m, &s, &us);
    if (r != 6)
      continue;
    uint64_t ts =
        month * 31ull + day;  // 31 is fine, need just monotonic order.
    ts = (ts * 24ull + h) * 3600 + m * 60ull + s;
    ts = ts * 1000000 + us;
    ts_lines.emplace_back(ts, line.ToStdString());
  }
  std::sort(ts_lines.begin(), ts_lines.end());
  for (auto it : ts_lines) {
    PERFETTO_LOG("%llu %s", it.first, it.second.c_str());
  }
}

}  // namespace trace_processor
}  // namespace perfetto
