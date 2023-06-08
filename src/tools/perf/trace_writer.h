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

#ifndef SRC_TOOLS_PERF_TRACE_WRITER_H_
#define SRC_TOOLS_PERF_TRACE_WRITER_H_

#include <linux/perf_event.h>
#include <unwindstack/Maps.h>
#include <cstdint>
#include <map>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "perfetto/base/status.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "src/profiling/common/callstack_trie.h"
#include "src/profiling/common/interner.h"
#include "src/profiling/common/interning_output.h"
#include "src/tools/perf/perf_file.h"

namespace perfetto {
namespace protos::pbzero {
class Trace;
}
namespace tools {
namespace perf {

class TraceWriter : public RecordVisitor {
 public:
  TraceWriter(const PerfFile* file, ::perfetto::protos::pbzero::Trace* trace);
  base::Status PerfSample(protos::PerfSample perf_sample) override;
  base::Status Mmap(protos::Mmap mmap) override;
  base::Status Mmap2(protos::Mmap2 mmap2) override;

  void set_append_to_trace(bool value) { append_to_trace_ = value; }

 private:
  class AdditionalCounterInterner {
   public:
    explicit AdditionalCounterInterner(TraceWriter* outer);
    std::optional<uint64_t> InternAdditionalCounter(uint64_t sample_id);
    void Write(::perfetto::protos::pbzero::InternedData* out);

   private:
    TraceWriter& outer_;
    uint64_t next_iid_ = 0;
    std::unordered_map<uint64_t, uint64_t> iids_;
    std::unordered_map<const perf_event_attr*, uint64_t> attrs_;
    std::vector<std::tuple<uint64_t, uint32_t, std::string>> dirty_values_;
  };

  class EventStream {
   public:
    EventStream(TraceWriter* outer, uint32_t sequence_id);
    ::perfetto::protos::pbzero::TracePacket* AddPacket();
    std::optional<uint64_t> InternAdditionalCounter(uint64_t sample_id);
    base::StatusOr<uint64_t> InternCallsite(const protos::PerfSample& sample);
    base::StatusOr<std::vector<profiling::Interned<profiling::Frame>>>
    CreateCallstack(const protos::PerfSample& sample) const;
    void WriteInternData(::perfetto::protos::pbzero::TracePacket* packet);

    uint64_t UpdateTimebaseCountFromDelta(uint64_t delta) {
      timebase_count_ += delta;
      return timebase_count_;
    }

   private:
    TraceWriter& outer_;
    uint32_t sequence_id_;
    profiling::InterningOutputTracker interning_output_;
    std::vector<profiling::GlobalCallstackTrie::Node*> dirty_nodes_;
    AdditionalCounterInterner additional_counter_interner_;
    uint64_t timebase_count_ = 0;
  };

  class EventStreamTracker {
   public:
    explicit EventStreamTracker(TraceWriter* outer);
    EventStream* GetStream(uint64_t sample_id);

   private:
    std::unique_ptr<EventStream> CreateEventStream(const perf_event_attr* attr);
    TraceWriter& outer_;
    uint32_t next_sequence_id_;
    std::map<uint64_t, EventStream*> id_mappings_;
    std::map<const perf_event_attr*, std::unique_ptr<EventStream>> streams_;
  };

  class Maps {
   public:
    explicit Maps(TraceWriter* outer);
    profiling::Interned<profiling::Frame> InternFrame(uint64_t ip);

   private:
    TraceWriter& outer_;
  };

  void ReportPidMissingMapping(uint32_t pid);

  const PerfFile& file_;
  ::perfetto::protos::pbzero::Trace& trace_;
  bool append_to_trace_ = true;
  EventStreamTracker tracker_;

  std::unordered_map<uint32_t, Maps> maps_;
  std::unordered_set<uint32_t> pid_missing_mappings_;
  profiling::GlobalCallstackTrie callstacks_;
};

}  // namespace perf
}  // namespace tools
}  // namespace perfetto

#endif  // SRC_TOOLS_PERF_TRACE_WRITER_H_
