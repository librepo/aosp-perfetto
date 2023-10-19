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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_TRACKER_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/protozero/field.h"
#include "protos/third_party/simpleperf/simpleperf.pbzero.h"
#include "src/trace_processor/importers/perf/address_range_map.h"
#include "src/trace_processor/importers/perf/attributes.h"
#include "src/trace_processor/importers/perf/features.h"
#include "src/trace_processor/importers/perf/perf_record.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/counter_tables_py.h"
#include "src/trace_processor/tables/track_tables_py.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class PerfTracker {
 public:
  explicit PerfTracker(TraceProcessorContext* context) : context_(*context) {}
  class Counter {
   public:
    Counter(tables::CounterTable* table,
            tables::PerfCounterTrackTable::Id track_id,
            uint32_t cpu)
        : table_(*table), track_id_(track_id), cpu_(cpu) {}

    void AddDelta(int64_t ts, double delta);
    void AddCount(int64_t ts, double count);

    uint32_t cpu() const { return cpu_; }
    tables::PerfCounterTrackTable::Id track_id() const { return track_id_; }

   private:
    tables::CounterTable& table_;
    tables::PerfCounterTrackTable::Id track_id_;
    const uint32_t cpu_;
    double last_count_{0};
  };

  class PerfSession {
   public:
    PerfSession(PerfTracker* outer, uint32_t perf_session_id)
        : outer_(*outer), perf_session_id_(perf_session_id) {}

    Counter* GetCounter(uint64_t event_id, uint32_t cpu);
    void InsertSample(const PerfRecord& record);

    uint32_t perf_session_id() const { return perf_session_id_; }

   private:
    tables::PerfCounterTrackTable::Id CreateTrackForSampleId(uint64_t sample_id,
                                                             uint32_t cpu);
    StringId ToCpuMode(protos::pbzero::Profiling::CpuMode cpu_mode);

    PerfTracker& outer_;
    const uint32_t perf_session_id_;
    base::FlatHashMap<uint64_t, std::unique_ptr<Counter>> counters_;
  };

  PerfSession* GetPerfSession(uint64_t sample_id);

  void AddEventTypeInfo(const perf_file::Attributes& attrs,
                        const perf_file::SimpleperfMetaInfo& info);

  void AddEventDescriptions(
      const perf_file::Attributes& attrs,
      const std::vector<perf_file::FeatureEventDescription>& descs);

  void AddSymbols(const protos::pbzero::SimpleperfFile::Entry::Decoder& entry);

  void Finalize();

 private:
  class SymbolMap {
   public:
    explicit SymbolMap(std::string path) : path_(std::move(path)) {}
    void AddSymbols(
        const protos::pbzero::SimpleperfFile::Entry::Decoder& entry);
    const std::string* Find(uint64_t rel_pc) const;
    const std::string& path() const { return path_; }

   private:
    const std::string path_;
    perf_file::AddressRangeMap<std::string> symbols_;
  };

  StringId GetCounterNameForSampleId(uint64_t sample_id);
  void UpdateCounterNames();
  void Symbolize();
  SymbolMap* FindSymbolMap(base::StringView path);

  TraceProcessorContext& context_;
  uint32_t next_perf_session_id{0};
  base::FlatHashMap<uint64_t, std::unique_ptr<PerfSession>> perf_sessions_;
  base::FlatHashMap<uint64_t, std::string> counter_names_;
  struct CounterMissingName {
    uint64_t sample_id;
    tables::PerfCounterTrackTable::Id track_id;
  };
  std::vector<CounterMissingName> counters_missing_name_;
  base::FlatHashMap<base::StringView, std::unique_ptr<SymbolMap>> symbol_maps_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_TRACKER_H_
