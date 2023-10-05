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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_TRACKER_H_

#include <cstdint>
#include <string>
#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/perf/perf_data_utils.h"
#include "src/trace_processor/importers/perf/perf_event.h"
#include "src/trace_processor/types/destructible.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

class PerfDataTracker : public Destructible {
 public:
  struct PerfFileSection {
    uint64_t offset;
    uint64_t size;

    uint64_t end() const { return offset + size; }
    std::string debug_string() const {
      return base::StackString<1024>("offset: %lu, size: %lu, end: %lu", offset,
                                     size, end())
          .ToStdString();
    }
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
    uint64_t ts = 0;
    uint32_t cpu = 0;
    std::vector<uint64_t> callchain;

    std::string debug_string() const {
      return base::StackString<1024>(
                 "ts: %lu, id: %lu, pid: %u, tid: %u, cpu: %u, callchain "
                 "size: %zu",
                 ts, id, pid, tid, cpu, callchain.size())
          .ToStdString();
    }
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

  PerfDataTracker(const PerfDataTracker&) = delete;
  PerfDataTracker& operator=(const PerfDataTracker&) = delete;
  PerfDataTracker() = default;
  ~PerfDataTracker() override;
  static PerfDataTracker* GetOrCreate(TraceProcessorContext* context) {
    if (!context->perf_data_tracker) {
      context->perf_data_tracker.reset(new PerfDataTracker());
    }
    return static_cast<PerfDataTracker*>(context->perf_data_tracker.get());
  }

  uint64_t ComputeCommonSampleType() {
    if (attrs_.empty()) {
      return 0;
    }
    common_sample_type_ = std::numeric_limits<uint64_t>::max();
    for (const auto& a : attrs_) {
      common_sample_type_ &= a.attr.sample_type;
    }
    return common_sample_type_;
  }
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

  void PushAttrAndIds(AttrAndIds data) { attrs_.push_back(std::move(data)); }

  void PushMmap2Record(Mmap2Record record) {
    mmap2_records_.push_back(std::move(record));
  }

  uint64_t common_sample_type() { return common_sample_type_; }

  PerfSample ParseSample(perfetto::trace_processor::perf_utils::BlobReader&,
                         uint64_t sample_offset);

 private:
  std::vector<AttrAndIds> attrs_;
  std::vector<Mmap2Record> mmap2_records_;
  uint64_t common_sample_type_;
};
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_TRACKER_H_
