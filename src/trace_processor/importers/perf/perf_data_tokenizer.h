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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_TOKENIZER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_TOKENIZER_H_

#include <stdint.h>
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/perf_event.h"

#include <map>
#include <string>
#include <vector>

#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/importers/common/trace_parser.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class PerfDataTokenizer : public ChunkedTraceReader {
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

  struct PerfSample {
    uint64_t id = 0;
    uint32_t pid = 0;
    uint32_t tid = 0;
    uint64_t time = 0;
    uint32_t cpu = 0;
    std::vector<uint64_t> callchain;
  };

  struct Mmap2Record {
    struct Numeric {
      uint32_t pid;
      uint32_t tid;
      uint64_t addr;
      uint64_t len;
      uint64_t pgoff;
      uint32_t maj;
      uint32_t min;
      uint64_t ino;
      uint64_t ino_generation;
      uint32_t prot;
      uint32_t flags;
    };
    Numeric num;
    std::string filename;
  };

  explicit PerfDataTokenizer(TraceProcessorContext*);
  ~PerfDataTokenizer() override;
  PerfDataTokenizer(const PerfDataTokenizer&) = delete;
  PerfDataTokenizer& operator=(const PerfDataTokenizer&) = delete;

  // ChunkedTraceReader implementation
  util::Status Parse(TraceBlobView) override;
  void NotifyEndOfFile() override;

 private:
  PerfSample ParsePerfSample(const TraceBlobView& blob, uint64_t sample_offset);

  Mmap2Record ParseMmap2Record(const TraceBlobView& blob,
                               uint64_t sample_offset,
                               uint64_t record_size);

  const perf_event_attr* Find(uint64_t id) const {
    for (const auto& attr_and_ids : attrs_) {
      if (auto x =
              std::find(attr_and_ids.ids.begin(), attr_and_ids.ids.end(), id);
          x == attr_and_ids.ids.end())
        continue;
      return &attr_and_ids.attr;
    }
    return nullptr;
  }

  TraceProcessorContext* context_;
  bool header_parsed_ = false;
  PerfHeader header_;
  uint64_t data_offset_ = 0;
  std::vector<AttrAndIds> attrs_;
  uint64_t common_sample_type_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_TOKENIZER_H_
