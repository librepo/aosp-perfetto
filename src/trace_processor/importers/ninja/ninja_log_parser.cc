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
// NinjaLogTokenizer class
// -----------------------------------------------------------------------------

NinjaLogTokenizer::NinjaLogTokenizer(TraceProcessorContext* ctx) : ctx_(ctx) {}
NinjaLogTokenizer::~NinjaLogTokenizer() = default;

void NinjaLogTokenizer::AppendLastJob() {
  const Job& job = last_job_;
  if (!job.valid)
    return;

  StringId name_id = ctx_->storage->InternString(base::StringView(job.names));
  int64_t dur = job.end - job.start;
  static constexpr int64_t kMsToNs = 1000 * 1000;
  int64_t start_ns = (cum_ts_ + job.start) * kMsToNs;
  int64_t dur_ns = dur * kMsToNs;

  ctx_->sorter->PushInlineTrackSlice(
      start_ns, InlineTrackSlice{cur_build_id_, name_id, dur_ns});
}

util::Status NinjaLogTokenizer::Parse(std::unique_ptr<uint8_t[]> buf,
                                      size_t len) {
  // Traces is read in chunks of arbitrary size, not aligned around \n.
  // Here we push everything into a vector and then consume from that. We could
  // do better like in ProtoTraceTokeniizer, but it's not worth it given that
  // ninja logs are never huge.
  const char* src = reinterpret_cast<const char*>(&buf[0]);
  log_.insert(log_.end(), src, src + len);

  // TODO actually deal with log_ and consume it.
  for (StringSplitter line(log_.data(), log_.size(), '\n'); line.Next();) {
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
      AppendLastJob();
      cum_ts_ += last_end_seen_;

      // Create a new "process" for each build. In the UI this causes each build
      // to be nested under a track group. |cur_build_id_| is the fake pid
      // (tgid) of the synthesized process.
      char proc_name[32];
      snprintf(proc_name, sizeof(proc_name), "Build %" PRIu32, ++cur_build_id_);
      StringId name_id = ctx_->storage->InternString(proc_name);
      ctx_->process_tracker->SetProcessNameIfUnset(
          ctx_->process_tracker->GetOrCreateProcess(cur_build_id_), name_id);
      last_job_ = Job();  // clear.
    }
    last_end_seen_ = *t_end;

    // If two hashes show up, they should show back-to-back (for consecutive
    // outputs of the same invocation).
    if (*cmdhash == last_job_.hash && *t_start == last_job_.start &&
        *t_end == last_job_.end) {
      last_job_.names.append(" ");
      last_job_.names.append(name);
      continue;
    }
    AppendLastJob();

    last_job_ = Job(*t_start, *t_end, *cmdhash);
    last_job_.names.append(name);
  }
  AppendLastJob();

  return util::OkStatus();
}

// -----------------------------------------------------------------------------
// NinjaLogParser class
// -----------------------------------------------------------------------------

NinjaLogParser::NinjaLogParser(TraceProcessorContext* ctx) : ctx_(ctx) {}
NinjaLogParser::~NinjaLogParser() = default;

void NinjaLogParser::ParseTracePacket(int64_t start_ns,
                                      TimestampedTracePiece ttp) {
  PERFETTO_CHECK(ttp.type == TimestampedTracePiece::Type::kInlineTrackSlice);
  auto& track_slice = ttp.track_slice;
  // TODO create workers per build id.
  if (track_slice.build_id != last_build_id_) {
    last_build_id_ = track_slice.build_id;
    workers_.clear();
  }

  Worker* worker = nullptr;
  int64_t end_ns = start_ns + track_slice.dur_ns;
  for (size_t i = 0; i < workers_.size(); ++i) {
    Worker& cur = workers_[i];
    if (start_ns < cur.busy_until)
      continue;
    if (!worker || cur.busy_until > worker->busy_until)
      worker = &cur;
  }
  if (worker) {
    worker->busy_until = end_ns;
  } else {
    uint32_t worker_id = ++last_tid_;
    char name[32];
    snprintf(name, sizeof(name), "Worker %zu", workers_.size() + 1);
    ctx_->process_tracker->UpdateThreadName(worker_id,
                                            ctx_->storage->InternString(name));
    auto utid = ctx_->process_tracker->UpdateThread(worker_id, last_build_id_);
    TrackId track_id = ctx_->track_tracker->InternThreadTrack(utid);
    workers_.emplace_back(Worker{end_ns, track_id});
    worker = &workers_.back();
  }

  ctx_->slice_tracker->Scoped(start_ns, worker->track_id, StringId::Null(),
                              track_slice.name, track_slice.dur_ns);
}

void NinjaLogParser::ParseFtracePacket(uint32_t,
                                       int64_t,
                                       TimestampedTracePiece) {
  PERFETTO_CHECK(false);
}

}  // namespace trace_processor
}  // namespace perfetto
