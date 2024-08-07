/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACK_TRACKER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACK_TRACKER_H_

#include <optional>

#include "perfetto/ext/base/string_utils.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/cpu_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"

namespace perfetto {
namespace trace_processor {

// Tracks and stores tracks based on track types, ids and scopes.
class TrackTracker {
 public:
  // Enum which groups global tracks to avoid an explosion of tracks at the top
  // level.
  // Try and keep members of this enum high level as every entry here
  // corresponds to ~1 extra UI track.
  enum class Group : uint32_t {
    kMemory = 0,
    kIo,
    kVirtio,
    kNetwork,
    kPower,
    kDeviceState,
    kThermals,
    kClockFrequency,
    kBatteryMitigation,

    // Keep this last.
    kSizeSentinel,
  };

  enum TrackType {
    kTrigger,
    kInterconnect,
    kChromeLegacyGlobalInstant,

    // CPU tracks
    kIrqCpu,
    kSortIrqCpu,
    kNapiGroCpu,
    kMaliIrqCpu,
    kMinFreqCpu,
    kMaxFreqCpu,
    kFuncgraphCpu,
    kPkvmHypervisor,
  };

  StringId FromTrackTypeToTrackName(TrackType type) {
    switch (type) {
      case kTrigger:
        return context_->storage->InternString("Trace Triggers");
      case kInterconnect:
        return context_->storage->InternString("Interconnect Events");
      case kChromeLegacyGlobalInstant:
        return StringId::Null();
      case kIrqCpu:
      case kSortIrqCpu:
      case kNapiGroCpu:
      case kMaxFreqCpu:
      case kMinFreqCpu:
      case kFuncgraphCpu:
      case kMaliIrqCpu:
      case kPkvmHypervisor:
        PERFETTO_FATAL("Cpu track");
    }
    PERFETTO_FATAL("For gcc");
  }

  StringId GetCpuTrackName(TrackType type, uint32_t cpu) {
    switch (type) {
      case kIrqCpu: {
        base::StackString<255> track_name("Irq Cpu %d", cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kSortIrqCpu: {
        base::StackString<255> track_name("SoftIrq Cpu %d", cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kNapiGroCpu: {
        base::StackString<255> track_name("Napi Gro Cpu %d", cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kMaxFreqCpu: {
        base::StackString<255> track_name("Cpu %" PRIu32 " Max Freq Limit",
                                          cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kMinFreqCpu: {
        base::StackString<255> track_name("Cpu %" PRIu32 " Min Freq Limit",
                                          cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kFuncgraphCpu: {
        base::StackString<255> track_name("swapper%" PRIu32 "-funcgraph", cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kMaliIrqCpu: {
        base::StackString<255> track_name("Mali Irq Cpu %d", cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kPkvmHypervisor: {
        base::StackString<255> track_name("pkVM Hypervisor CPU %d", cpu);
        return context_->storage->InternString(track_name.c_str());
      }
      case kTrigger:
      case kChromeLegacyGlobalInstant:
      case kInterconnect:
        PERFETTO_FATAL("Not a CPU track");
    }
    PERFETTO_FATAL("For GCC");
  }

  std::optional<TrackId>* FromTrackTypeToUniqueTrack(TrackType type) {
    switch (type) {
      case kTrigger:
        return &trigger_track_id_;
      case kInterconnect:
        return &interconnect_events_track_id_;
      case kChromeLegacyGlobalInstant:
        return &chrome_global_instant_track_id_;
      case kIrqCpu:
      case kSortIrqCpu:
      case kNapiGroCpu:
      case kMaxFreqCpu:
      case kMinFreqCpu:
      case kFuncgraphCpu:
      case kMaliIrqCpu:
      case kPkvmHypervisor:
        PERFETTO_FATAL("Not unique track");
    }
    PERFETTO_FATAL("For gcc");
  }

  using SetArgsCallback = std::function<void(ArgsTracker::BoundInserter&)>;

  explicit TrackTracker(TraceProcessorContext*);

  TrackId InternUniqueTrack(TrackType type) {
    auto* track_id = FromTrackTypeToUniqueTrack(type);
    if (track_id->has_value()) {
      return track_id->value();
    }
    tables::TrackTable::Row row;
    row.name = FromTrackTypeToTrackName(type);
    row.machine_id = context_->machine_id();
    *track_id = context_->storage->mutable_track_table()->Insert(row).id;

    if (type == kChromeLegacyGlobalInstant) {
      context_->args_tracker->AddArgsTo(track_id->value())
          .AddArg(source_key_, Variadic::String(chrome_source_));
    }

    return track_id->value();
  }

  // Interns a global track keyed by CPU + name into the storage.
  TrackId InternCpuTrack(TrackType type, uint32_t cpu) {
    StringId name = GetCpuTrackName(type, cpu);
    auto it = cpu_tracks_.find(std::make_pair(name, cpu));
    if (it != cpu_tracks_.end()) {
      return it->second;
    }

    tables::CpuTrackTable::Row row(name);
    row.ucpu = context_->cpu_tracker->GetOrCreateCpu(cpu);
    row.machine_id = context_->machine_id();
    auto id = context_->storage->mutable_cpu_track_table()->Insert(row).id;
    cpu_tracks_[std::make_pair(name, cpu)] = id;
    return id;
  }

  // Interns a thread track into the storage.
  TrackId InternThreadTrack(UniqueTid utid);

  // Interns a process track into the storage.
  TrackId InternProcessTrack(UniquePid upid);

  // Interns a Fuchsia async track into the storage.
  TrackId InternFuchsiaAsyncTrack(StringId name,
                                  uint32_t upid,
                                  int64_t correlation_id);

  // Interns a given GPU track into the storage.
  TrackId InternGpuTrack(const tables::GpuTrackTable::Row& row);

  // Interns a GPU work period track into the storage.
  TrackId InternGpuWorkPeriodTrack(
      const tables::GpuWorkPeriodTrackTable::Row& row);

  // Interns a legacy Chrome async event track into the storage.
  TrackId InternLegacyChromeAsyncTrack(StringId name,
                                       uint32_t upid,
                                       int64_t trace_id,
                                       bool trace_id_is_process_scoped,
                                       StringId source_scope);

  // Interns a track for legacy Chrome process-scoped instant events into the
  // storage.
  TrackId InternLegacyChromeProcessInstantTrack(UniquePid upid);

  // Lazily creates the track for legacy Chrome global instant events.
  TrackId GetOrCreateLegacyChromeGlobalInstantTrack() {
    return InternUniqueTrack(kChromeLegacyGlobalInstant);
  }

  // Returns the ID of the implicit trace-global default track for triggers
  // received by the service.
  TrackId GetOrCreateTriggerTrack() { return InternUniqueTrack(kTrigger); }

  // Returns the ID of the track for Google Interconnect events
  TrackId GetOrCreateInterconnectTrack() {
    return InternUniqueTrack(kInterconnect);
  }

  // Interns a global counter track into the storage.
  TrackId InternGlobalCounterTrack(Group group,
                                   StringId name,
                                   SetArgsCallback = {},
                                   StringId unit = kNullStringId,
                                   StringId description = kNullStringId);

  // Interns a counter track associated with a cpu into the storage.
  TrackId InternCpuCounterTrack(StringId name, uint32_t cpu);

  // Interns a counter track associated with a thread into the storage.
  TrackId InternThreadCounterTrack(StringId name, UniqueTid utid);

  // Interns a counter track associated with a process into the storage.
  TrackId InternProcessCounterTrack(StringId name,
                                    UniquePid upid,
                                    StringId unit = kNullStringId,
                                    StringId description = kNullStringId);

  // Interns a counter track associated with an irq into the storage.
  TrackId InternIrqCounterTrack(StringId name, int32_t irq);

  // Interns a counter track associated with an softirq into the storage.
  TrackId InternSoftirqCounterTrack(StringId name, int32_t softirq);

  // Interns a counter track associated with a GPU into the storage.
  TrackId InternGpuCounterTrack(StringId name, uint32_t gpu_id);

  // Interns energy counter track associated with a
  // Energy breakdown into the storage.
  TrackId InternEnergyCounterTrack(StringId name,
                                   int32_t consumer_id,
                                   StringId consumer_type,
                                   int32_t ordinal);

  // Interns a per process energy consumer counter track associated with a
  // Energy Uid into the storage.
  TrackId InternEnergyPerUidCounterTrack(StringId name,
                                         int32_t consumer_id,
                                         int32_t uid);

  // Interns a track associated with a Linux device (where a Linux device
  // implies a kernel-level device managed by a Linux driver).
  TrackId InternLinuxDeviceTrack(StringId name);

  // Creates a counter track associated with a GPU into the storage.
  TrackId CreateGpuCounterTrack(StringId name,
                                uint32_t gpu_id,
                                StringId description = StringId::Null(),
                                StringId unit = StringId::Null());

  // Creates a counter track for values within perf samples.
  // The tracks themselves are managed by PerfSampleTracker.
  TrackId CreatePerfCounterTrack(StringId name,
                                 tables::PerfSessionTable::Id perf_session_id,
                                 uint32_t cpu,
                                 bool is_timebase);

  // NOTE:
  // The below method should only be called by AsyncTrackSetTracker

  // Creates and inserts a global async track into the storage.
  TrackId CreateGlobalAsyncTrack(StringId name, StringId source);

  // Creates and inserts a Android async track into the storage.
  TrackId CreateProcessAsyncTrack(StringId name,
                                  UniquePid upid,
                                  StringId source);

 private:
  struct GpuTrackTuple {
    StringId track_name;
    StringId scope;
    int64_t context_id;

    friend bool operator<(const GpuTrackTuple& l, const GpuTrackTuple& r) {
      return std::tie(l.track_name, l.scope, l.context_id) <
             std::tie(r.track_name, r.scope, r.context_id);
    }
  };
  struct GpuWorkPeriodTrackTuple {
    StringId track_name;
    uint32_t gpu_id;
    int32_t uid;

    friend bool operator<(const GpuWorkPeriodTrackTuple& l,
                          const GpuWorkPeriodTrackTuple& r) {
      return std::tie(l.track_name, l.gpu_id, l.uid) <
             std::tie(r.track_name, r.gpu_id, r.uid);
    }
  };
  struct ChromeTrackTuple {
    std::optional<int64_t> upid;
    int64_t trace_id = 0;
    StringId source_scope = StringId::Null();

    friend bool operator<(const ChromeTrackTuple& l,
                          const ChromeTrackTuple& r) {
      return std::tie(l.trace_id, l.upid, l.source_scope) <
             std::tie(r.trace_id, r.upid, r.source_scope);
    }
  };
  static constexpr size_t kGroupCount =
      static_cast<uint32_t>(Group::kSizeSentinel);

  TrackId InternTrackForGroup(Group group);

  std::array<std::optional<TrackId>, kGroupCount> group_track_ids_;

  std::map<UniqueTid, TrackId> thread_tracks_;
  std::map<UniquePid, TrackId> process_tracks_;
  std::map<int64_t /* correlation_id */, TrackId> fuchsia_async_tracks_;

  std::map<std::pair<StringId, uint32_t /* cpu */>, TrackId> cpu_tracks_;

  std::map<GpuTrackTuple, TrackId> gpu_tracks_;
  std::map<ChromeTrackTuple, TrackId> chrome_tracks_;
  std::map<UniquePid, TrackId> chrome_process_instant_tracks_;
  std::map<std::pair<StringId, int32_t /*uid*/>, TrackId> uid_tracks_;
  std::map<GpuWorkPeriodTrackTuple, TrackId> gpu_work_period_tracks_;

  std::map<StringId, TrackId> global_counter_tracks_by_name_;
  std::map<std::pair<StringId, uint32_t>, TrackId> cpu_counter_tracks_;
  std::map<std::pair<StringId, UniqueTid>, TrackId> utid_counter_tracks_;
  std::map<std::pair<StringId, UniquePid>, TrackId> upid_counter_tracks_;
  std::map<std::pair<StringId, int32_t>, TrackId> irq_counter_tracks_;
  std::map<std::pair<StringId, int32_t>, TrackId> softirq_counter_tracks_;
  std::map<std::pair<StringId, uint32_t>, TrackId> gpu_counter_tracks_;
  std::map<std::pair<StringId, int32_t>, TrackId> energy_counter_tracks_;
  std::map<std::pair<StringId, int32_t>, TrackId> uid_counter_tracks_;
  std::map<std::pair<StringId, int32_t>, TrackId>
      energy_per_uid_counter_tracks_;
  std::map<StringId, TrackId> linux_device_tracks_;

  std::optional<TrackId> chrome_global_instant_track_id_;
  std::optional<TrackId> trigger_track_id_;
  std::optional<TrackId> interconnect_events_track_id_;

  const StringId source_key_ = kNullStringId;
  const StringId trace_id_key_ = kNullStringId;
  const StringId trace_id_is_process_scoped_key_ = kNullStringId;
  const StringId source_scope_key_ = kNullStringId;
  const StringId category_key_ = kNullStringId;

  const StringId fuchsia_source_ = kNullStringId;
  const StringId chrome_source_ = kNullStringId;

  TraceProcessorContext* const context_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACK_TRACKER_H_
