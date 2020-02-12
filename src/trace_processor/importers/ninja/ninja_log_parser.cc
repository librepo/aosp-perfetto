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
#include "src/trace_processor/slice_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/track_tracker.h"
#include "src/trace_processor/process_tracker.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_splitter.h"

namespace perfetto {
namespace trace_processor {

using base::StringSplitter;

NinjaLogParser::NinjaLogParser(TraceProcessorContext* ctx) : context_(ctx) {}
NinjaLogParser::~NinjaLogParser() = default;

// ChunkedTraceReader implementation
util::Status NinjaLogParser::Parse(std::unique_ptr<uint8_t[]> buf, size_t len) {
  auto* ctx = context_;
  const char* src = reinterpret_cast<const char*>(&buf[0]);
  log_.insert(log_.end(), src, src + len);

  auto cat_id = ctx->storage->InternString("ninja");

  auto process_last_job = [&] {
    Worker* worker = nullptr;
    for (size_t i = 0; i < workers_.size(); ++i) {
      Worker& cur = workers_[i];
      if (last_job_.start >= cur.busy_until) {
        cur.busy_until = last_job_.end;
        worker = &cur;
        break;
      }
    }
    if (!worker) {
      uint32_t worker_id = ++last_tid_;
      ctx->process_tracker->UpdateThreadName(worker_id, ctx->storage->InternString("Worker"));
      auto utid = ctx->process_tracker->UpdateThread(worker_id, cur_build_id_);
      TrackId track_id = ctx->track_tracker->InternThreadTrack(utid);
      // PERFETTO_LOG("New %u %u %u %u", worker_id, cur_build_id_, utid, track_id.value);
      workers_.emplace_back(Worker{last_job_.end, track_id});
      worker = &workers_.back();
    }

    StringId name_id = ctx->storage->InternString(base::StringView(last_job_.names));
    int64_t dur = last_job_.end - last_job_.start;
    // PERFETTO_LOG("%lld [%lld - %lld] ", cum_ts_, (cum_ts_ + last_job_.start), (cum_ts_ + last_job_.end));
    // PERFETTO_LOG("%lld [%lld - %lld] ", cum_ts_, (cum_ts_ + last_job_.end), (cum_ts_ + last_job_.end));
    int64_t scaling = 1000000;
    ctx->slice_tracker->Scoped((cum_ts_ + last_job_.start) * scaling, worker->track_id, cat_id, name_id, dur * scaling);
    // ctx->slice_tracker->Scoped((cum_ts_ + last_job_.end) * scaling, worker->track_id, cat_id, name_id, dur * scaling);
  };

  for (StringSplitter line(log_.data(), log_.size(), '\n'); line.Next();) {
    // PERFETTO_LOG("%s", ss.cur_token());
    static const char kHeader[] = "# ninja log v";
    if (!parsed_header_ && base::StartsWith(line.cur_token(), kHeader)) {
      parsed_header_ = true;
      auto version = base::CStringToUInt32(line.cur_token() + strlen(kHeader));
      if (!version || *version < 5 || *version > 6)
        return util::Status("Unsupported ninja log version");
      if (*version == 6)
        line.Next();  // Skip one further line (TODO check w/ Nico).
      continue;
    }

    // For each line.
    StringSplitter tok(&line, '\t');
    auto t_start = base::CStringToInt64(tok.Next() ? tok.cur_token() : "");
    auto t_end = base::CStringToInt64(tok.Next() ? tok.cur_token() : "");
    tok.Next();  // Ignore restat.
    const char* name = tok.Next() ? tok.cur_token() : nullptr;
    auto cmdhash = base::CStringToInt64(tok.Next() ? tok.cur_token() : "", 16);

    if (!t_start || !t_end || !name || !cmdhash) {
      PERFETTO_ELOG("Line error");
      continue;  // TODO: signal parsing error.
    }
    if (!last_end_seen_ || *t_end < last_end_seen_) {
      PERFETTO_ELOG("newwww");
      if (last_end_seen_) process_last_job();
      cum_ts_ += last_end_seen_;
      // This is the first entry of a new (possibly incremental) build.
      ++cur_build_id_;
      StringId proc_name_id = ctx->storage->InternString("Build log");
      ctx->process_tracker->StartNewProcess(base::nullopt, base::nullopt, cur_build_id_, proc_name_id);
      workers_.clear();
      last_job_ = Job();  // Not quite, process it.
    }
    last_end_seen_ = *t_end;

    if (*cmdhash == last_job_.hash) {
      last_job_.names.append(name);
      continue;
    }


    process_last_job();

    last_job_ = Job(*t_start, *t_end, *cmdhash);
    last_job_.names.append(name);
  }
  process_last_job();

  // TODO very last job.
  return util::OkStatus();
}

}  // namespace trace_processor
}  // namespace perfetto
