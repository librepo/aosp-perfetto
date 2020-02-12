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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_NINJA_NINJA_LOG_PARSER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_NINJA_NINJA_LOG_PARSER_H_

#include <stdint.h>

#include <map>
#include <string>

#include "src/trace_processor/trace_parser.h"


namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class NinjaLogParser : public ChunkedTraceReader {
 public:
  explicit NinjaLogParser(TraceProcessorContext*);
  ~NinjaLogParser() override;

  // ChunkedTraceReader implementation
  util::Status Parse(std::unique_ptr<uint8_t[]>, size_t) override;

 private:
  struct Job {
    Job() : Job(0,0,0) {}
    Job(int64_t s, int64_t e, int64_t h) : start(s), end(e), hash(h) {}
    int64_t start;
    int64_t end;
    int64_t hash;
    std::string names;
  };

  struct Worker {
    int64_t busy_until;
    TrackId track_id;
  };

  TraceProcessorContext* const context_;
  std::vector<char> log_;
  bool parsed_header_ = false;
  int64_t last_end_seen_ = 0;
  uint32_t cur_build_id_ = 0;
  Job last_job_;
  uint32_t last_tid_ = 0;
  std::vector<Worker> workers_;
  int64_t cum_ts_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_NINJA_NINJA_LOG_PARSER_H_
