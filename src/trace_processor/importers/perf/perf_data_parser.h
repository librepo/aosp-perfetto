/*
 * Copyright (C) 2023 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_PARSER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_PARSER_H_

#include <stdint.h>
#include "src/trace_processor/importers/perf/perf_event.h"

#include <map>
#include <string>
#include <vector>

#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/importers/common/trace_parser.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class PerfDataParser : public ChunkedTraceReader {
 public:
  struct PerfFileSection {
    uint64_t offset;
    uint64_t size;

    uint64_t end() const { return offset + size; }
  };

  struct PerfHeader {
    static constexpr char PERF_MAGIC[] = "PERFILE2";

    char magic[8];
    uint64_t size;
    // Size of PerfFileAttr struct.
    uint64_t attr_size;
    PerfFileSection attrs;
    PerfFileSection data;
    PerfFileSection event_types;
    uint64_t flags;
    uint64_t flags1[3];

    uint64_t num_attrs() const { return attrs.size / attr_size; }
  };

  struct PerfFileAttr {
    perf_event_attr attr;
    PerfFileSection ids;
  };

  struct AttrAndIds {
    perf_event_attr attr;
    std::vector<uint64_t> ids;
  };

  explicit PerfDataParser(TraceProcessorContext*);
  ~PerfDataParser() override;
  PerfDataParser(const PerfDataParser&) = delete;
  PerfDataParser& operator=(const PerfDataParser&) = delete;

  // ChunkedTraceReader implementation
  util::Status Parse(TraceBlobView) override;
  void NotifyEndOfFile() override;

 private:
  TraceProcessorContext* ctx_;
  bool header_parsed_ = false;
  PerfHeader header_;
  uint64_t data_offset_ = 0;
  std::vector<AttrAndIds> attrs_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_PARSER_H_
