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

#include "src/trace_processor/importers/ninja/ninja_log_parser.h"
#include "perfetto/ext/base/string_splitter.h"
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/process_tracker.h"
#include "src/trace_processor/slice_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/trace_sorter.h"
#include "src/trace_processor/track_tracker.h"

namespace perfetto {
namespace trace_processor {

using base::StringSplitter;

// -----------------------------------------------------------------------------
// NinjaLogParser class
// -----------------------------------------------------------------------------

NinjaLogParser::NinjaLogParser(TraceProcessorContext* ctx) : ctx_(ctx) {}
NinjaLogParser::~NinjaLogParser() = default;

util::Status NinjaLogParser::Parse(std::unique_ptr<uint8_t[]> buf, size_t len) {
  // Traces is read in chunks of arbitrary size, not aligned around \n.
  // Here we push everything into a vector and then consume from that.
  const char* src = reinterpret_cast<const char*>(&buf[0]);
  log_.insert(log_.end(), src, src + len);

  // Only process until the last full line.
  size_t valid_size = log_.size();
  for (; valid_size > 0 && log_[valid_size - 1] != '\n'; --valid_size) {
  }

  for (StringSplitter line(log_.data(), valid_size, '\n'); line.Next();) {
    static const char kHeader[] = "# ninja log v";
    if (!header_parsed_) {
      if (!base::StartsWith(line.cur_token(), kHeader))
        return util::Status("Failed to parse ninja log header");
      header_parsed_ = true;
      auto version = base::CStringToUInt32(line.cur_token() + strlen(kHeader));
      if (!version || *version < 5 || *version > 6)
        return util::Status("Unsupported ninja log version");
      if (*version == 6)
        line.Next();  // Skip one further header line (TODO check w/ Nico).
      continue;
    }

    // Each line in the ninja log looks as follows:
    // 4 12  1579224178  ui/assets/modal.scss  832a958a9e234dfa
    // Where:
    // [4, 12] are the timestamps in ms of [start, end] of the job (measured
    //      from the beginning of the build.
    // 1579224178 is the "restat" (ignored).
    // ui/assets/modal.scss is the name of the generated / built file.
    // 832a958a9e234dfa is a hash of the compiler invocation and the timestamp.
    //    in rare cases this shows up more than once in a log file. e.g., when
    //    GN actionsps generate > 1 output per invocation (e.g., protos).
    StringSplitter tok(&line, '\t');
    auto t_start = base::CStringToInt64(tok.Next() ? tok.cur_token() : "");
    auto t_end = base::CStringToInt64(tok.Next() ? tok.cur_token() : "");
    tok.Next();  // Ignore restat.
    const char* name = tok.Next() ? tok.cur_token() : nullptr;
    auto cmdhash = base::CStringToUInt64(tok.Next() ? tok.cur_token() : "", 16);

    if (!t_start || !t_end || !name || !cmdhash) {
      ctx_->storage->IncrementStats(stats::ninja_parse_errors);
      continue;
    }

    // The same log file can contain timestamps for different builds. The only
    // way we can tell when a new build starts is by detecting the end timestamp
    // breaking monotonicity.
    if (last_end_seen_ == 0 || *t_end < last_end_seen_) {
      cum_ts_ += last_end_seen_;
      // Create a new "process" for each build. In the UI this causes each build
      // to be nested under a track group. |cur_build_id_| is the fake pid
      // (tgid) of the synthesized process.
      char proc_name[32];
      snprintf(proc_name, sizeof(proc_name), "Build %" PRIu32, ++cur_build_id_);
      StringId name_id = ctx_->storage->InternString(proc_name);
      ctx_->process_tracker->SetProcessNameIfUnset(
          ctx_->process_tracker->GetOrCreateProcess(cur_build_id_), name_id);
    }
    last_end_seen_ = *t_end;

    int64_t abs_start = cum_ts_ + *t_start;
    int64_t abs_end = cum_ts_ + *t_end;

    // If two hashes show up, they should show back-to-back (for consecutive
    // outputs of the same invocation).
    if (!jobs_.empty() && *cmdhash == jobs_.back().hash &&
        abs_start == jobs_.back().start && abs_end == jobs_.back().end) {
      jobs_.back().names.append(" ");
      jobs_.back().names.append(name);
      continue;
    }

    jobs_.emplace_back(cur_build_id_, abs_start, abs_end, *cmdhash, name);
  }
  log_.erase(log_.begin(), log_.begin() + ssize_t(valid_size));
  return util::OkStatus();
}

void NinjaLogParser::NotifyEndOfFile() {
  std::sort(jobs_.begin(), jobs_.end(),
            [](const Job& x, const Job& y) { return x.start < y.start; });

  struct Worker {
    int64_t busy_until;
    TrackId track_id;
  };
  std::map<uint32_t /*build_id*/, std::vector<Worker>> workers_by_build;
  uint32_t last_worker_id = 0;

  for (const auto& job : jobs_) {
    Worker* worker = nullptr;
    auto& workers = workers_by_build[job.build_id];
    for (Worker& cur : workers) {
      if (job.start < cur.busy_until)
        continue;
      // if (!worker || cur.busy_until > worker->busy_until)
      worker = &cur;
      break;
    }
    if (worker) {
      worker->busy_until = job.end;
    } else {
      uint32_t worker_id = ++last_worker_id;
      char name[32];
      snprintf(name, sizeof(name), "Worker %zu", workers.size() + 1);
      StringId name_id = ctx_->storage->InternString(name);
      auto utid = ctx_->process_tracker->UpdateThread(worker_id, job.build_id);
      ctx_->process_tracker->SetThreadNameIfUnset(utid, name_id);
      TrackId track_id = ctx_->track_tracker->InternThreadTrack(utid);
      workers.emplace_back(Worker{/*busy_until=*/job.end, track_id});
      worker = &workers.back();
    }

    static constexpr int64_t kMsToNs = 1000 * 1000;
    int64_t dur_ns = (job.end - job.start) * kMsToNs;
    StringId name_id = ctx_->storage->InternString(base::StringView(job.names));
    ctx_->slice_tracker->Scoped(job.start * kMsToNs, worker->track_id,
                                StringId::Null(), name_id, dur_ns);
  }
}

}  // namespace trace_processor
}  // namespace perfetto
