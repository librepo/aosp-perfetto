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

#include <limits>
#include <optional>
#include <string>
#include <variant>

#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/containers/string_pool.h"
#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/cpu_tracker.h"
#include "src/trace_processor/importers/common/global_args_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/types/variadic.h"

namespace perfetto {
namespace trace_processor {

// Tracks and stores tracks based on track types, ids and scopes.
class TrackTracker {
 public:
  enum class TrackClassification {
    // Global tracks, unique per trace.
    kTrigger,
    kInterconnect,
    kChromeLegacyGlobalInstant,

    // General tracks.
    kThread,
    kProcess,
    kLinuxDevice,
    kChromeProcessInstant,
    kAsync,

    // Irq tracks.
    kIrqCount,

    // Softirq tracks.
    kSoftirqCount,

    // Gpu tracks.
    kGpuFrequency,

    // Cpu tracks.
    kIrqCpu,
    kSoftirqCpu,
    kNapiGroCpu,
    kMaliIrqCpu,
    kMinFreqCpu,
    kMaxFreqCpu,
    kFuncgraphCpu,
    kPkvmHypervisor,

    // Cpu counter tracks.
    kCpuFrequency,
    kCpuFrequencyThrottle,
    kCpuMaxFrequencyLimit,
    kCpuMinFrequencyLimit,

    kCpuIdle,
    kCpuIdleState,
    kCpuUtilization,
    kCpuCapacity,
    kCpuNumberRunning,

    // Time CPU spent in state.
    kUserTime,
    kNiceUserTime,
    kSystemModeTime,
    kIoWaitTime,
    kIrqTime,
    kSoftIrqTime,
    kCpuIdleTime,

    // Not set. Legacy, never use for new tracks.
    kUnknown
  };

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

  using SetArgsCallback = std::function<void(ArgsTracker::BoundInserter&)>;

  explicit TrackTracker(TraceProcessorContext*);

  // Interns any track into TrackTable.
  TrackId InternTrack(TrackClassification,
                      std::optional<ArgSetId> dimensions,
                      StringId name = kNullStringId);

  // Pushes track into TrackTable. Replaces previously existing track.
  TrackId CreateTrack(TrackClassification,
                      std::optional<ArgSetId> dimensions,
                      StringId name = kNullStringId);

  // Interns a unique track into the storage.
  TrackId InternGlobalTrack(TrackClassification);

  // Interns a global track keyed by track type + CPU into the storage.
  TrackId InternCpuTrack(TrackClassification, uint32_t cpu);

  // Interns a thread track into the storage.
  TrackId InternThreadTrack(UniqueTid utid);

  // Interns a process track into the storage.
  TrackId InternProcessTrack(UniquePid upid);

  // Interns a given GPU track into the storage.
  TrackId InternGpuTrack(const tables::GpuTrackTable::Row& row);

  // Interns a global counter track into the storage.
  TrackId InternGlobalCounterTrack(Group group,
                                   StringId name,
                                   SetArgsCallback = {},
                                   StringId unit = kNullStringId,
                                   StringId description = kNullStringId);

  // Interns a counter track associated with a cpu into the storage.
  TrackId InternCpuCounterTrack(TrackClassification, uint32_t cpu);

  // Interns a counter track associated with a GPU into the storage.
  TrackId InternGpuCounterTrack(TrackClassification, uint32_t gpu_id);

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

  // Interns a counter track associated with a cpu into the storage.
  TrackId InternCpuIdleStateTrack(uint32_t cpu, StringId state);

  // Interns a counter track associated with a thread into the storage.
  TrackId LegacyInternThreadCounterTrack(StringId name, UniqueTid utid);

  // Interns a counter track associated with a process into the storage.
  TrackId InternLegacyProcessCounterTrack(StringId name,
                                          UniquePid upid,
                                          StringId unit = kNullStringId,
                                          StringId description = kNullStringId);

  // Interns a counter track associated with an irq into the storage.
  TrackId InternIrqCounterTrack(TrackClassification, int32_t irq);

  // Interns a counter track associated with an softirq into the storage.
  TrackId InternSoftirqCounterTrack(TrackClassification, int32_t softirq);

  // Interns energy counter track associated with a
  // Energy breakdown into the storage.
  TrackId InternLegacyEnergyCounterTrack(StringId name,
                                         int32_t consumer_id,
                                         StringId consumer_type,
                                         int32_t ordinal);

  // Interns a per process energy consumer counter track associated with a
  // Energy Uid into the storage.
  TrackId InternLegacyEnergyPerUidCounterTrack(StringId name,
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

  // Interns a Fuchsia async track into the storage.
  TrackId InternFuchsiaAsyncTrack(StringId name,
                                  uint32_t upid,
                                  int64_t correlation_id);

  // NOTE:
  // The below method should only be called by AsyncTrackSetTracker

  // Creates and inserts a global async track into the storage.
  TrackId CreateGlobalAsyncTrack(StringId name, StringId source);

  // Creates and inserts a Android async track into the storage.
  TrackId CreateProcessAsyncTrack(StringId name,
                                  UniquePid upid,
                                  StringId source);

 private:
  using DimensionsVector = std::vector<GlobalArgsTracker::Arg>;

  class Dimension {
   public:
    enum class Integer {
      kUtid,
      kUpid,
      kUcpu,
      kUid,
      kGpu,
      kIrq,
      kSoftIrq,
      kEnergyConsumerId
    };
    enum class String { kCpuIdleState, kLinuxDeviceName, kAsyncTrackName };

    explicit Dimension(TraceProcessorContext* context)
        : utid_id_(context->storage->InternString("utid")),
          upid_id_(context->storage->InternString("upid")),
          ucpu_id_(context->storage->InternString("ucpu")),
          uid_id_(context->storage->InternString("uid")),
          gpu_id_(context->storage->InternString("gpu")),
          irq_id_(context->storage->InternString("irq")),
          softirq_id_(context->storage->InternString("softirq")),
          energy_consumer_id_id_(
              context->storage->InternString("energy_consumer_id")),
          cpu_idle_state_(context->storage->InternString("cpu_idle_state")),
          linux_device_name_(
              context->storage->InternString("linux_device_name")),
          async_track_name_(context->storage->InternString("async_track_name")),
          context_(context) {}

    StringId GetString(Integer dimension) const {
      switch (dimension) {
        case Integer::kUcpu:
          return ucpu_id_;
        case Integer::kUpid:
          return upid_id_;
        case Integer::kUtid:
          return utid_id_;
        case Integer::kUid:
          return uid_id_;
        case Integer::kIrq:
          return irq_id_;
        case Integer::kSoftIrq:
          return softirq_id_;
        case Integer::kGpu:
          return gpu_id_;
        case Integer::kEnergyConsumerId:
          return energy_consumer_id_id_;
      }
      PERFETTO_FATAL("For GCC");
    }
    StringId GetString(String dimension) const {
      switch (dimension) {
        case String::kCpuIdleState:
          return cpu_idle_state_;
        case String::kLinuxDeviceName:
          return linux_device_name_;
        case String::kAsyncTrackName:
          return async_track_name_;
      }
      PERFETTO_FATAL("For GCC");
    }

    void AddIntegerDimension(Dimension::Integer dimension,
                             int64_t val,
                             DimensionsVector& args) const {
      GlobalArgsTracker::Arg arg;
      StringId key = GetString(dimension);
      arg.flat_key = key;
      arg.key = key;
      arg.value = Variadic::Integer(val);

      // Those will not be used.
      arg.row = std::numeric_limits<uint32_t>::max();
      arg.column = nullptr;

      args.push_back(arg);
    }

    void AddStringDimension(Dimension::String dimension,
                            StringId val,
                            DimensionsVector& args) const {
      GlobalArgsTracker::Arg arg;
      StringId key = GetString(dimension);
      arg.flat_key = key;
      arg.key = key;
      arg.value = Variadic::String(val);

      // Those will not be used.
      arg.row = std::numeric_limits<uint32_t>::max();
      arg.column = nullptr;

      args.push_back(arg);
    }

    ArgSetId GetDimensionsArgSetId(const DimensionsVector& args) const {
      return context_->global_args_tracker->AddArgSet(
          args, 0, static_cast<uint32_t>(args.size()));
    }

   private:
    const StringId utid_id_;
    const StringId upid_id_;
    const StringId ucpu_id_;
    const StringId uid_id_;
    const StringId gpu_id_;
    const StringId irq_id_;
    const StringId softirq_id_;
    const StringId energy_consumer_id_id_;

    const StringId cpu_idle_state_;
    const StringId linux_device_name_;
    const StringId async_track_name_;

    TraceProcessorContext* context_;
  };

  struct TrackMapKey {
    TrackClassification classification;
    std::optional<ArgSetId> dimensions_arg_set_id;
    std::optional<StringId> name = std::nullopt;

    friend bool operator<(const TrackMapKey& l, const TrackMapKey& r) {
      if (l.classification == TrackTracker::TrackClassification::kUnknown) {
        return std::tie(l.classification, l.dimensions_arg_set_id, l.name) <
               std::tie(r.classification, r.dimensions_arg_set_id, r.name);
      }

      return std::tie(l.classification, l.dimensions_arg_set_id) <
             std::tie(r.classification, r.dimensions_arg_set_id);
    }
  };

  struct GpuTrackTuple {
    StringId track_name;
    StringId scope;
    int64_t context_id;

    friend bool operator<(const GpuTrackTuple& l, const GpuTrackTuple& r) {
      return std::tie(l.track_name, l.scope, l.context_id) <
             std::tie(r.track_name, r.scope, r.context_id);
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

  std::string GetClassification(TrackClassification type) {
    switch (type) {
      case TrackClassification::kTrigger:
        return "triggers";
      case TrackClassification::kInterconnect:
        return "interconnect_events";
      case TrackClassification::kChromeLegacyGlobalInstant:
        return "legacy_chrome_global_instants";
      case TrackClassification::kThread:
        return "thread";
      case TrackClassification::kProcess:
        return "process";
      case TrackClassification::kChromeProcessInstant:
        return "chrome_process_instant";
      case TrackClassification::kLinuxDevice:
        return "linux_device";
      case TrackClassification::kAsync:
        return "async";
      case TrackClassification::kIrqCount:
        return "irq_count_num";
      case TrackClassification::kSoftirqCount:
        return "softirq_count_num";
      case TrackClassification::kGpuFrequency:
        return "gpu_frequency";
      case TrackClassification::kFuncgraphCpu:
        return "cpu_funcgraph";
      case TrackClassification::kIrqCpu:
        return "cpu_irq";
      case TrackClassification::kIrqTime:
        return "cpu_irq_time";
      case TrackClassification::kMaliIrqCpu:
        return "cpu_mali_irq";
      case TrackClassification::kNapiGroCpu:
        return "cpu_napi_gro";
      case TrackClassification::kSoftirqCpu:
        return "cpu_softirq";
      case TrackClassification::kSoftIrqTime:
        return "cpu_softirq_time";
      case TrackClassification::kPkvmHypervisor:
        return "pkvm_hypervisor";
      case TrackClassification::kMaxFreqCpu:
        return "cpu_max_frequency";
      case TrackClassification::kMinFreqCpu:
        return "cpu_min_frequency";
      case TrackClassification::kCpuFrequency:
        return "cpu_frequency";
      case TrackClassification::kCpuFrequencyThrottle:
        return "cpu_frequency_throttle";
      case TrackClassification::kCpuMinFrequencyLimit:
        return "cpu_min_frequency_limit";
      case TrackClassification::kCpuMaxFrequencyLimit:
        return "cpu_max_frequency_limit";
      case TrackClassification::kCpuCapacity:
        return "cpu_capacity";
      case TrackClassification::kCpuIdle:
        return "cpu_idle";
      case TrackClassification::kCpuIdleTime:
        return "cpu_idle_time";
      case TrackClassification::kCpuIdleState:
        return "cpu_idle_state";
      case TrackClassification::kIoWaitTime:
        return "cpu_io_wait_time";
      case TrackClassification::kCpuNumberRunning:
        return "cpu_nr_running";
      case TrackClassification::kCpuUtilization:
        return "cpu_utilization";
      case TrackClassification::kSystemModeTime:
        return "cpu_system_mode_time";
      case TrackClassification::kUserTime:
        return "cpu_user_time";
      case TrackClassification::kNiceUserTime:
        return "cpu_nice_user_time";

      case TrackClassification::kUnknown:
        return "N/A";
    }
    PERFETTO_FATAL("For GCC");
  }

  TrackId InternTrackForGroup(Group);

  std::array<std::optional<TrackId>, kGroupCount> group_track_ids_;

  std::map<TrackMapKey, TrackId> tracks_;

  std::map<GpuTrackTuple, TrackId> gpu_tracks_;
  std::map<ChromeTrackTuple, TrackId> chrome_tracks_;

  std::map<StringId, TrackId> global_counter_tracks_;

  const StringId source_key_ = kNullStringId;
  const StringId trace_id_key_ = kNullStringId;
  const StringId trace_id_is_process_scoped_key_ = kNullStringId;
  const StringId source_scope_key_ = kNullStringId;
  const StringId category_key_ = kNullStringId;

  const StringId fuchsia_source_ = kNullStringId;
  const StringId chrome_source_ = kNullStringId;

  TraceProcessorContext* const context_;
  const Dimension dims_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_COMMON_TRACK_TRACKER_H_
