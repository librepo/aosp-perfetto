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
#include "src/trace_processor/importers/bugreport/analyzers/performance_analyzer.h"
#include "src/trace_processor/importers/bugreport/log_range.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/common/slice_tracker.h"
#include "src/trace_processor/importers/proto/async_track_set_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"

#include <regex>
#include <chrono>

namespace perfetto {
namespace trace_processor {

struct LockInfo {
  int64_t contention_start_time;
  int64_t owner_start_time;
  int64_t end_time;
  std::string owner_file;
};

struct LockSample {
  std::string process;
  bool main;
  std::string thread;
  int64_t duration;
  std::string file;
  std::string line;
  std::string owner_file;
  std::string owner_line;
  std::string sample_percent;
};

static LockSample toLockSample(std::string line) {
  // 20003 dvm_lock_sample
  // (process|3),(main|1|5),(thread|3),(time|1|3),(file|3),(line|1|5),(ownerfile|3),(ownerline|1|5),(sample_percent|1|6)
  auto entries = base::SplitString(line.substr(1, line.size() - 2), ",");
  std::chrono::milliseconds durationMs(base::StringToUInt32(entries[3]).value());
  int64_t durationNs = std::chrono::duration_cast<std::chrono::nanoseconds>(durationMs).count();
  return LockSample{
      entries[0], static_cast<bool>(base::StringToUInt32(entries[1]).value()),
      entries[2], durationNs,
      entries[4], entries[5],
      entries[6], entries[7],
      entries[8]};
}

PerformanceAnalyzer::PerformanceAnalyzer(TraceProcessorContext* context)
    : context_(context) {}

void PerformanceAnalyzer::Analyze() {
  auto log_tbl = context_->storage->mutable_android_log_table();

  std::unordered_map<std::string, std::unordered_map<std::string, std::vector<LockInfo>>> locks;
  for (const auto& entry :
       LogRange(context_, {log_tbl->tag().eq("dvm_lock_sample")})) {
    auto sample = toLockSample(entry.msg);
    auto lock_ts = entry.timestamp - sample.duration;
    auto& proc_locks = locks[sample.process];
    auto& thread_locks = proc_locks[sample.thread];
    if (thread_locks.empty() ||
        thread_locks.back().contention_start_time != lock_ts) {
      LockInfo li{lock_ts, lock_ts, entry.timestamp, sample.owner_file};
      thread_locks.push_back(li);
    } else {
      auto& last_lock = thread_locks.back();
      if (last_lock.owner_file == sample.owner_file) {
        last_lock.end_time = entry.timestamp;
      } else {
        LockInfo li{lock_ts, last_lock.end_time, entry.timestamp,
                    sample.owner_file};
        thread_locks.push_back(li);
      }
    }
  }

  for (const auto& proc_locks : locks) {
    auto group =
        TrackGroupTracker::GetOrCreate(context_)->GetOrCreateTrackGroup(
            proc_locks.first);
    for (const auto& thread_locks : proc_locks.second) {
      auto lock_track =
          group.CreateStateTrack(base::StringView(thread_locks.first));
      for (const auto& lock_section : thread_locks.second) {
        lock_track.setState(lock_section.owner_start_time,
                            base::StringView(lock_section.owner_file));
        lock_track.clearState(lock_section.end_time);
      }
    }
  }

}

}  // namespace trace_processor
}  // namespace perfetto
