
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_RECORD_TOKENIZER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_RECORD_TOKENIZER_H_

#include <cstdint>
#include <optional>
#include <set>
#include "local_perf_event.h"

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"
#include "src/trace_processor/importers/perf/attributes.h"
#include "src/trace_processor/importers/perf/mapping_tracker.h"
#include "src/trace_processor/importers/perf/perf_data_decoder.h"
#include "src/trace_processor/importers/perf/perf_record.h"
#include "src/trace_processor/storage/trace_storage.h"  // For std::hash overloads
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

template <>
struct std::hash<
    std::pair<::perfetto::trace_processor::tables::StackProfileMappingTable::Id,
              uint64_t>> {
  using argument_type = std::pair<
      ::perfetto::trace_processor::tables::StackProfileMappingTable::Id,
      uint64_t>;
  using result_type = size_t;

  result_type operator()(const argument_type& r) const {
    return std::hash<::perfetto::trace_processor::tables::
                         StackProfileMappingTable::Id>{}(r.first) ^
           std::hash<uint64_t>{}(r.second);
  }
};

namespace perfetto {
namespace trace_processor {

struct PerfRecordSample {
  util::Status Parse(const PerfRecordData&, const perf_file::Attributes*);
  uint64_t id;
  const perf_event_attr* attr;

  uint64_t time;

  std::optional<uint64_t> ip;

  uint64_t stream_id;

  uint32_t cpu;
  uint64_t period;

 private:
};

struct PerfFrame {
  uint64_t ip;
  protos::pbzero::Profiling::CpuMode cpu_mode;
};

class CallsiteTracker {
 public:
  explicit CallsiteTracker(TraceProcessorContext* context,
                           MappingTracker* mappings)
      : context_(*context), mappings_(*mappings) {}

  std::optional<tables::StackProfileCallsiteTable::Id> AddCallchain(
      uint32_t pid,
      const std::vector<PerfFrame>&);

 private:
  struct Node {
    Node(Node* in_parent,
         tables::StackProfileFrameTable::Id in_frame_id,
         tables::StackProfileCallsiteTable::Id in_callsite_id,
         uint32_t in_depth)
        : parent_(in_parent),
          frame_id(in_frame_id),
          callsite_id(in_callsite_id),
          depth(in_depth) {}

    // Root node
    Node() : parent_(nullptr), frame_id(), callsite_id(), depth(0) {}

    class NodeComparator {
     public:
      using is_transparent = void;
      bool operator()(const Node& lhs, const Node& rhs) const {
        return lhs.frame_id < rhs.frame_id;
      }

      bool operator()(const Node& lhs,
                      tables::StackProfileFrameTable::Id rhs) const {
        return lhs.frame_id < rhs;
      }

      bool operator()(tables::StackProfileFrameTable::Id lhs,
                      const Node& rhs) const {
        return lhs < rhs.frame_id;
      }
    };
    Node* const parent_;
    const tables::StackProfileFrameTable::Id frame_id;
    const tables::StackProfileCallsiteTable::Id callsite_id;
    std::set<Node, NodeComparator> children_;
    const uint32_t depth;
  };

  Node* GetOrCreateChild(Node* parent,
                         tables::StackProfileFrameTable::Id frame_id);

  tables::StackProfileMappingTable::Id GetDummyMapping();

  tables::StackProfileFrameTable::Id InsertFrame(uint32_t pid,
                                                 const PerfFrame& frame);

  TraceProcessorContext& context_;
  MappingTracker& mappings_;
  Node root_{};
  std::optional<tables::StackProfileMappingTable::Id> dummy_mapping_;
  base::FlatHashMap<std::pair<tables::StackProfileMappingTable::Id, uint64_t>,
                    tables::StackProfileFrameTable::Id>
      frames_index_;
};

class PerfRecordTokenizer {
 public:
  PerfRecordTokenizer(TraceProcessorContext* context,
                      const perf_file::Attributes* attributes,
                      MappingTracker* mapping_tracker)
      : context_(*context),
        attributes_(*attributes),
        mappings_(*mapping_tracker) {}
  util::Status ParseRecord(const PerfRecordData& record);

 private:
  util::Status ParseSample(const PerfRecordData& record);
  bool ParseSampleRead(PerfDataDecoder&,
                       uint64_t read_format,
                       std::vector<PerfRecord::ReadGroup>& out);
  bool ParseSampleReadGroup(PerfDataDecoder&,
                            uint64_t read_format,
                            uint64_t num_records,
                            std::vector<PerfRecord::ReadGroup>& out);

  bool ParseSampleCallchain(PerfDataDecoder& decoder,
                            protos::pbzero::Profiling::CpuMode cpu_mode,
                            std::vector<PerfFrame>& out);

  util::Status ParseMmap(const PerfRecordData&);
  util::Status ParseMmap2(const PerfRecordData&);
  bool ParseCommonMmapFields(PerfDataDecoder&, MappingTracker::Mapping&);

  TraceProcessorContext& context_;
  const perf_file::Attributes& attributes_;
  MappingTracker& mappings_;

  CallsiteTracker callsites_{&context_, &mappings_};
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_RECORD_TOKENIZER_H_
