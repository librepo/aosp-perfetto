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

#include "src/trace_processor/importers/perf/perf_tracker.h"
#include <cstdint>
#include <iostream>
#include <memory>
#include <utility>

#include "perfetto/base/flat_set.h"
#include "perfetto/base/logging.h"
#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/process_tracker.h"
#include "src/trace_processor/importers/proto/profile_packet_utils.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

void PerfTracker::PerfSession::InsertSample(const PerfRecord& record) {
  outer_.context_.storage->mutable_perf_sample_table()->Insert(
      {record.timestamp,
       outer_.context_.process_tracker->UpdateThread(record.tid, record.pid),
       record.cpu, ToCpuMode(record.cpu_mode), record.callsite_id, std::nullopt,
       perf_session_id_});
}

StringId PerfTracker::PerfSession::ToCpuMode(
    protos::pbzero::Profiling::CpuMode cpu_mode) {
  return outer_.context_.storage->InternString(
      ProfilePacketUtils::StringifyCpuMode(cpu_mode));
}

PerfTracker::PerfSession* PerfTracker::GetPerfSession(uint64_t sample_id) {
  if (auto* perf_session = perf_sessions_.Find(sample_id); perf_session) {
    return perf_session->get();
  }
  return perf_sessions_
      .Insert(sample_id,
              std::make_unique<PerfSession>(this, next_perf_session_id++))
      .first->get();
}

StringId PerfTracker::GetCounterNameForSampleId(uint64_t sample_id) {
  return context_.storage->InternString(
      base::StringView("sample_id: " + std::to_string(sample_id)));
}

void PerfTracker::Counter::AddDelta(int64_t ts, double delta) {
  last_count_ += delta;
  table_.Insert({ts, track_id_, last_count_});
}

void PerfTracker::Counter::AddCount(int64_t ts, double count) {
  last_count_ = count;
  table_.Insert({ts, track_id_, last_count_});
}

PerfTracker::Counter* PerfTracker::PerfSession::GetCounter(uint64_t sample_id,
                                                           uint32_t cpu) {
  if (auto* counter = counters_.Find(sample_id); counter) {
    return counter->get();
  }

  for (auto it = counters_.GetIterator(); it; ++it) {
    PERFETTO_CHECK(it.value()->cpu() == cpu);
  }

  return counters_
      .Insert(sample_id, std::make_unique<Counter>(
                             outer_.context_.storage->mutable_counter_table(),
                             CreateTrackForSampleId(sample_id, cpu), cpu))
      .first->get();
}

tables::PerfCounterTrackTable::Id
PerfTracker::PerfSession::CreateTrackForSampleId(uint64_t sample_id,
                                                 uint32_t cpu) {
  // TODO(carlscab): this should only be true if sample_id == group_leader_id
  const bool is_timebase = true;
  auto id =
      outer_.context_.storage->mutable_perf_counter_track_table()
          ->Insert({kNullStringId, std::nullopt, std::nullopt, kNullStringId,
                    kNullStringId, perf_session_id_, cpu, is_timebase})
          .id;

  outer_.counters_missing_name_.push_back({sample_id, id});

  return id;
}

void PerfTracker::AddEventTypeInfo(const perf_file::Attributes& attrs,
                                   const perf_file::SimpleperfMetaInfo& info) {
  for (auto it = attrs.id_mapping().GetIterator(); it; ++it) {
    if (auto* name =
            info.event_type_info.Find({it.value()->type, it.value()->config});
        name) {
      counter_names_.Insert(it.key(), *name);
    }
  }
}

void PerfTracker::AddEventDescriptions(
    const perf_file::Attributes& attrs,
    const std::vector<perf_file::FeatureEventDescription>& descs) {
  base::FlatSet<uint64_t> seen_ids;
  for (auto& desc : descs) {
    for (auto id : desc.ids) {
      counter_names_.Insert(id, desc.event_string);
      if (!seen_ids.insert(id).second) {
        PERFETTO_ELOG("Duplicate id in FEATURE_EVENT_DESC: %" PRIu64, id);
      }
    }
  }
  for (auto it = attrs.id_mapping().GetIterator(); it; ++it) {
    if (!seen_ids.count(it.key())) {
      PERFETTO_ELOG("Did not id in FEATURE_EVENT_DESC: %" PRIu64, it.key());
    }
  }
}

void PerfTracker::Finalize() {
  UpdateCounterNames();
  Symbolize();
}

void PerfTracker::UpdateCounterNames() {
  for (const auto& entry : counters_missing_name_) {
    if (auto* name = counter_names_.Find(entry.sample_id); name) {
      context_.storage->mutable_perf_counter_track_table()
          ->FindById(entry.track_id)
          .value()
          .set_name(context_.storage->InternString(base::StringView(*name)));
    }
  }
}

void PerfTracker::Symbolize() {
  const StringId kEmpty = context_.storage->InternString("");
  const auto& mappings = context_.storage->stack_profile_mapping_table();
  for (auto frame =
           context_.storage->mutable_stack_profile_frame_table()->IterateRows();
       frame; ++frame) {
    if (frame.name() != kEmpty) {
      continue;
    }
    auto mapping = mappings.FindById(frame.mapping()).value();
    auto* sym_map = FindSymbolMap(context_.storage->GetString(mapping.name()));
    if (!sym_map) {
      continue;
    }
    auto* name = sym_map->Find(static_cast<uint64_t>(frame.rel_pc()));
    if (!name) {
      continue;
    }
    frame.set_name(context_.storage->InternString(base::StringView(*name)));
  }
}

void PerfTracker::AddSymbols(
    const protos::pbzero::SimpleperfFile::Entry::Decoder& entry) {
  std::cout << "SymbolMap::AddSymbols " << std::endl;
  auto* syms = symbol_maps_.Find(entry.path());
  if (!syms) {
    auto map = std::make_unique<SymbolMap>(entry.path().ToStdString());
    base::StringView path(map->path());
    syms = symbol_maps_.Insert(path, std::move(map)).first;
  }
  (*syms)->AddSymbols(entry);
}

void PerfTracker::SymbolMap::AddSymbols(
    const protos::pbzero::SimpleperfFile::Entry::Decoder& entry) {
  for (auto raw_symbol = entry.symbol(); raw_symbol; ++raw_symbol) {
    protos::pbzero::SimpleperfFile::Symbol::Decoder symbol(*raw_symbol);
    std::cout << "SymbolMap::AddSymbol " << symbol.name().ToStdString()
              << std::endl;
    uint64_t start = symbol.start_vaddr();
    uint64_t end = start + symbol.length();
    symbols_.RemoveOverlapsAndInsert({start, end}, symbol.name().ToStdString());
  }
}
const std::string* PerfTracker::SymbolMap::Find(uint64_t rel_pc) const {
  return symbols_.Find(rel_pc);
}

PerfTracker::SymbolMap* PerfTracker::FindSymbolMap(base::StringView path) {
  auto sym_map = symbol_maps_.Find(path);
  if (!sym_map) {
    return nullptr;
  }

  // TODO(carlscab): Handle kernel symbols more gracefully
  // The Symbol table has an entry for /[kernel.kallsyms] but the mapping path
  // is /[kernel.kallsyms]_stext
  if (path.EndsWith("]_stext")) {
    sym_map = symbol_maps_.Find(path.substr(0, path.size() - 6));
  }

  if (!sym_map) {
    return nullptr;
  }

  return (*sym_map).get();
}

}  // namespace trace_processor
}  // namespace perfetto
