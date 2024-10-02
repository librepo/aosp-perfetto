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

#include "src/trace_processor/importers/common/track_tracker.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "src/trace_processor/importers/common/args_tracker.h"
#include "src/trace_processor/importers/common/cpu_tracker.h"
#include "src/trace_processor/importers/common/process_track_translation_table.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/tables/track_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/types/variadic.h"

namespace perfetto {
namespace trace_processor {

namespace {

const char* GetNameForGroup(TrackTracker::Group group) {
  switch (group) {
    case TrackTracker::Group::kMemory:
      return "Memory";
    case TrackTracker::Group::kIo:
      return "IO";
    case TrackTracker::Group::kVirtio:
      return "Virtio";
    case TrackTracker::Group::kNetwork:
      return "Network";
    case TrackTracker::Group::kPower:
      return "Power";
    case TrackTracker::Group::kDeviceState:
      return "Device State";
    case TrackTracker::Group::kThermals:
      return "Thermals";
    case TrackTracker::Group::kClockFrequency:
      return "Clock Freqeuncy";
    case TrackTracker::Group::kBatteryMitigation:
      return "Battery Mitigation";
    case TrackTracker::Group::kSizeSentinel:
      PERFETTO_FATAL("Unexpected size passed as group");
  }
  PERFETTO_FATAL("For GCC");
}

}  // namespace

TrackTracker::TrackTracker(TraceProcessorContext* context)
    : source_key_(context->storage->InternString("source")),
      trace_id_key_(context->storage->InternString("trace_id")),
      trace_id_is_process_scoped_key_(
          context->storage->InternString("trace_id_is_process_scoped")),
      source_scope_key_(context->storage->InternString("source_scope")),
      category_key_(context->storage->InternString("category")),
      fuchsia_source_(context->storage->InternString("fuchsia")),
      chrome_source_(context->storage->InternString("chrome")),
      context_(context),
      dims_(context) {}

StringId TrackTracker::Dimension::GetString(Integer dimension) const {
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
    case Integer::kPerfSessionId:
      return perf_session_id_;
  }
  PERFETTO_FATAL("For GCC");
}

StringId TrackTracker::Dimension::GetString(String dimension) const {
  switch (dimension) {
    case String::kCpuIdleState:
      return cpu_idle_state_;
    case String::kLinuxDeviceName:
      return linux_device_name_;
    case String::kAsyncTrackName:
      return async_track_name_;
    case String::kScope:
      return scope_name_;
  }
  PERFETTO_FATAL("For GCC");
}

void TrackTracker::Dimension::PushDimension(Dimension::Integer dimension,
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

void TrackTracker::Dimension::PushDimension(Dimension::String dimension,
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

ArgSetId TrackTracker::Dimension::Digest(const DimensionsVector& args) const {
  return context_->global_args_tracker->AddArgSet(
      args, 0, static_cast<uint32_t>(args.size()));
}

ArgSetId TrackTracker::Dimension::AddDimension(Dimension::Integer dimension,
                                               int64_t val) const {
  DimensionsVector vec;
  PushDimension(dimension, val, vec);
  return Digest(vec);
}

ArgSetId TrackTracker::Dimension::AddDimension(Dimension::String dimension,
                                               StringId val) const {
  DimensionsVector vec;
  PushDimension(dimension, val, vec);
  return Digest(vec);
}

TrackId TrackTracker::InternTrack(TrackClassification classification,
                                  std::optional<ArgSetId> dimensions,
                                  StringId name) {
  auto it = tracks_.find({classification, dimensions});
  if (it != tracks_.end())
    return it->second;

  tables::TrackTable::Row row;
  row.classification = context_->storage->InternString(
      std::string(GetClassification(classification)).c_str());
  row.dimensions = dimensions;
  row.machine_id = context_->machine_id();
  row.name = name;

  TrackId id = context_->storage->mutable_track_table()->Insert(row).id;
  tracks_[{classification, dimensions}] = id;
  return id;
}

TrackId TrackTracker::CreateAsyncTrack(std::optional<ArgSetId> dimensions,
                                       StringId name) {
  tables::TrackTable::Row row;
  row.classification = context_->storage->InternString(
      std::string(GetClassification(TrackClassification::kAsync)).c_str());
  row.dimensions = dimensions;
  row.machine_id = context_->machine_id();
  row.name = name;

  TrackId id = context_->storage->mutable_track_table()->Insert(row).id;
  tracks_[{TrackTracker::TrackClassification::kAsync, dimensions}] = id;
  return id;
}

TrackId TrackTracker::InternProcessTrack(
    TrackClassification classification,
    UniquePid upid,
    std::optional<ArgSetId> use_other_dimension,
    StringId name) {
  ArgSetId dims_id = use_other_dimension.has_value()
                         ? use_other_dimension.value()
                         : dims_.AddDimension(Dimension::Integer::kUpid, upid);
  auto it = tracks_.find({classification, dims_id});
  if (it != tracks_.end())
    return it->second;

  tables::ProcessTrackTable::Row row(name);
  row.upid = upid;
  row.dimensions = dims_id;
  row.classification = context_->storage->InternString(
      GetClassification(classification).c_str());
  row.machine_id = context_->machine_id();

  auto track_id =
      context_->storage->mutable_process_track_table()->Insert(row).id;
  tracks_[{classification, dims_id}] = track_id;
  return track_id;
}

TrackId TrackTracker::InternThreadTrack(UniqueTid utid) {
  ArgSetId dims_id = dims_.AddDimension(Dimension::Integer::kUtid, utid);

  auto it = tracks_.find({TrackClassification::kThread, dims_id});
  if (it != tracks_.end())
    return it->second;

  tables::ThreadTrackTable::Row row;
  row.utid = utid;
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kThread).c_str());
  row.dimensions = dims_id;
  row.machine_id = context_->machine_id();

  auto track_id =
      context_->storage->mutable_thread_track_table()->Insert(row).id;
  tracks_[{TrackClassification::kThread, dims_id}] = track_id;
  return track_id;
}

TrackId TrackTracker::InternProcessTrack(UniquePid upid) {
  ArgSetId dims_id = dims_.AddDimension(Dimension::Integer::kUpid, upid);
  auto it = tracks_.find({TrackClassification::kProcess, dims_id});
  if (it != tracks_.end())
    return it->second;

  tables::ProcessTrackTable::Row row;
  row.upid = upid;
  row.dimensions = dims_id;
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kProcess).c_str());
  row.machine_id = context_->machine_id();

  auto track_id =
      context_->storage->mutable_process_track_table()->Insert(row).id;
  tracks_[{TrackClassification::kProcess, dims_id}] = track_id;
  return track_id;
}

TrackId TrackTracker::InternCpuTrack(TrackClassification type, uint32_t cpu) {
  auto ucpu = context_->cpu_tracker->GetOrCreateCpu(cpu);
  ArgSetId dims_id = dims_.AddDimension(Dimension::Integer::kUcpu, ucpu.value);

  auto it = tracks_.find({type, dims_id});
  if (it != tracks_.end()) {
    return it->second;
  }

  std::optional<std::string> track_name;
  if (type == TrackTracker::TrackClassification::kIrqCpu)
    track_name = base::StackString<255>("Irq Cpu %u", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kSoftirqCpu)
    track_name = base::StackString<255>("SoftIrq Cpu %u", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kNapiGroCpu)
    track_name = base::StackString<255>("Napi Gro Cpu %u", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kMaxFreqCpu)
    track_name = base::StackString<255>("Cpu %u Max Freq Limit", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kMinFreqCpu)
    track_name = base::StackString<255>("Cpu %u Min Freq Limit", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kFuncgraphCpu)
    track_name = base::StackString<255>("swapper%u -funcgraph", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kMaliIrqCpu)
    track_name = base::StackString<255>("Mali Irq Cpu %u", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kPkvmHypervisor)
    track_name = base::StackString<255>("pkVM Hypervisor CPU %u", cpu).c_str();

  tables::CpuTrackTable::Row row;
  row.ucpu = ucpu;
  row.machine_id = context_->machine_id();
  row.classification =
      context_->storage->InternString(GetClassification(type).c_str());
  row.dimensions = dims_id;
  if (track_name) {
    row.name = context_->storage->InternString(track_name.value().c_str());
  }

  auto id = context_->storage->mutable_cpu_track_table()->Insert(row).id;

  tracks_[{type, dims_id}] = id;
  return id;
}

TrackId TrackTracker::InternGlobalTrack(TrackClassification type) {
  auto it = tracks_.find({type, std::nullopt});
  if (it != tracks_.end())
    return it->second;

  StringId name;
  if (type == TrackTracker::TrackClassification::kTrigger)
    name = context_->storage->InternString("Trace Triggers");
  if (type == TrackTracker::TrackClassification::kInterconnect)
    name = context_->storage->InternString("Interconnect Events");

  TrackId track_id = InternTrack(type, std::nullopt, name);
  tracks_[{type, std::nullopt}] = track_id;

  if (type == TrackClassification::kChromeLegacyGlobalInstant) {
    context_->args_tracker->AddArgsTo(track_id).AddArg(
        source_key_, Variadic::String(chrome_source_));
  }

  return track_id;
}

TrackId TrackTracker::LegacyInternFuchsiaAsyncTrack(StringId name,
                                                    uint32_t upid,
                                                    int64_t correlation_id) {
  return LegacyInternLegacyChromeAsyncTrack(name, upid, correlation_id, false,
                                            StringId());
}

TrackId TrackTracker::InternGpuTrack(const tables::GpuTrackTable::Row& row) {
  TrackTracker::Dimension::DimensionsVector dims;
  dims_.PushDimension(Dimension::Integer::kGpu, row.context_id.value_or(0),
                      dims);
  dims_.PushDimension(Dimension::String::kScope, row.scope, dims);
  ArgSetId dims_id = dims_.Digest(dims);

  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.dimensions_arg_set_id = dims_id;
  key.name = row.name;

  auto it = tracks_.find(key);
  if (it != tracks_.end())
    return it->second;

  auto row_copy = row;
  row_copy.classification = context_->storage->InternString(
      std::string(GetClassification(TrackClassification::kUnknown)).c_str());
  row_copy.dimensions = dims_id;
  row_copy.machine_id = context_->machine_id();

  auto id = context_->storage->mutable_gpu_track_table()->Insert(row_copy).id;
  tracks_[key] = id;
  return id;
}

TrackId TrackTracker::LegacyInternGpuWorkPeriodTrack(
    const tables::GpuWorkPeriodTrackTable::Row& row) {
  TrackTracker::Dimension::DimensionsVector dims;
  dims_.PushDimension(Dimension::Integer::kGpu, row.gpu_id, dims);
  dims_.PushDimension(Dimension::Integer::kUid, row.uid, dims);
  ArgSetId dims_id = dims_.Digest(dims);

  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.dimensions_arg_set_id = dims_id;
  key.name = row.name;

  auto it = tracks_.find(key);
  if (it != tracks_.end())
    return it->second;

  tables::GpuWorkPeriodTrackTable::Row row_copy = row;
  row_copy.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kUnknown).c_str());
  row_copy.dimensions = dims_id;
  row_copy.machine_id = context_->machine_id();

  auto id = context_->storage->mutable_gpu_work_period_track_table()
                ->Insert(row_copy)
                .id;
  tracks_[key] = id;
  return id;
}

TrackId TrackTracker::LegacyInternLegacyChromeAsyncTrack(
    StringId raw_name,
    uint32_t upid,
    int64_t trace_id,
    bool trace_id_is_process_scoped,
    StringId source_scope) {
  TrackTracker::Dimension::DimensionsVector dims;
  dims_.PushDimension(Dimension::String::kScope, source_scope, dims);

  if (trace_id_is_process_scoped)
    dims_.PushDimension(Dimension::Integer::kUpid, upid, dims);
  ArgSetId dims_id = dims_.Digest(dims);

  const StringId name =
      context_->process_track_translation_table->TranslateName(raw_name);

  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.cookie = trace_id;
  key.dimensions_arg_set_id = dims_id;

  auto it = tracks_.find(key);
  if (it != tracks_.end()) {
    if (name != kNullStringId) {
      // The track may have been created for an end event without name. In
      // that case, update it with this event's name.
      auto& tracks = *context_->storage->mutable_track_table();
      auto rr = *tracks.FindById(it->second);
      if (rr.name() == kNullStringId) {
        rr.set_name(name);
      }
    }
    return it->second;
  }

  // Legacy async tracks are always drawn in the context of a process, even if
  // the ID's scope is global.
  tables::ProcessTrackTable::Row track(name);
  track.upid = upid;
  track.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kUnknown).c_str());
  track.dimensions = dims_id;
  track.machine_id = context_->machine_id();

  TrackId id =
      context_->storage->mutable_process_track_table()->Insert(track).id;
  tracks_[key] = id;

  context_->args_tracker->AddArgsTo(id)
      .AddArg(source_key_, Variadic::String(chrome_source_))
      .AddArg(trace_id_key_, Variadic::Integer(trace_id))
      .AddArg(trace_id_is_process_scoped_key_,
              Variadic::Boolean(trace_id_is_process_scoped))
      .AddArg(source_scope_key_, Variadic::String(source_scope));

  return id;
}

TrackId TrackTracker::LegacyCreateGlobalAsyncTrack(StringId name,
                                                   StringId source) {
  ArgSetId dims_id =
      dims_.AddDimension(Dimension::String::kAsyncTrackName, name);
  TrackId track_id = CreateAsyncTrack(dims_id, name);
  if (!source.is_null()) {
    context_->args_tracker->AddArgsTo(track_id).AddArg(
        source_key_, Variadic::String(source));
  }
  return track_id;
}

TrackId TrackTracker::LegacyCreateProcessAsyncTrack(StringId raw_name,
                                                    UniquePid upid,
                                                    StringId source) {
  const StringId name =
      context_->process_track_translation_table->TranslateName(raw_name);

  TrackTracker::Dimension::DimensionsVector dims;
  dims_.PushDimension(Dimension::String::kAsyncTrackName, name, dims);
  dims_.PushDimension(Dimension::Integer::kUpid, upid, dims);
  ArgSetId dims_id = dims_.Digest(dims);

  tables::ProcessTrackTable::Row row(name);
  row.upid = upid;
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kAsync).c_str());
  row.machine_id = context_->machine_id();
  row.dimensions = dims_id;

  auto id = context_->storage->mutable_process_track_table()->Insert(row).id;
  if (!source.is_null()) {
    context_->args_tracker->AddArgsTo(id).AddArg(source_key_,
                                                 Variadic::String(source));
  }
  return id;
}

TrackId TrackTracker::InternLegacyChromeProcessInstantTrack(UniquePid upid) {
  TrackId track_id = InternProcessTrack(
      TrackTracker::TrackClassification::kChromeProcessInstant, upid);
  context_->args_tracker->AddArgsTo(track_id).AddArg(
      source_key_, Variadic::String(chrome_source_));

  return track_id;
}

TrackId TrackTracker::InternGlobalCounterTrack(TrackTracker::Group group,
                                               StringId name,
                                               SetArgsCallback callback,
                                               StringId unit,
                                               StringId description) {
  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.name = name;

  auto it = tracks_.find(key);
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::CounterTrackTable::Row row(name);
  row.parent_id = InternTrackForGroup(group);
  row.unit = unit;
  row.description = description;
  row.machine_id = context_->machine_id();
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kUnknown).c_str());

  TrackId track =
      context_->storage->mutable_counter_track_table()->Insert(row).id;
  tracks_[key] = track;

  if (callback) {
    auto inserter = context_->args_tracker->AddArgsTo(track);
    callback(inserter);
  }

  return track;
}

TrackId TrackTracker::InternCpuCounterTrack(TrackClassification type,
                                            uint32_t cpu) {
  auto ucpu = context_->cpu_tracker->GetOrCreateCpu(cpu);
  ArgSetId dims_id = dims_.AddDimension(Dimension::Integer::kUcpu, ucpu.value);

  std::optional<std::string> maybe_name;
  if (type == TrackTracker::TrackClassification::kCpuFrequency)
    maybe_name = "cpufreq";
  if (type == TrackTracker::TrackClassification::kCpuFrequencyThrottle)
    maybe_name = "cpufreq_throttle";
  if (type == TrackTracker::TrackClassification::kCpuIdle)
    maybe_name = "cpuidle";
  if (type == TrackTracker::TrackClassification::kUserTime)
    maybe_name = "cpu.times.user_ns";
  if (type == TrackTracker::TrackClassification::kNiceUserTime)
    maybe_name = "cpu.times.user_nice_ns";
  if (type == TrackTracker::TrackClassification::kSystemModeTime)
    maybe_name = "cpu.times.system_mode_ns";
  if (type == TrackTracker::TrackClassification::kCpuIdleTime)
    maybe_name = "cpu.times.idle_ns";
  if (type == TrackTracker::TrackClassification::kIoWaitTime)
    maybe_name = "cpu.times.io_wait_ns";
  if (type == TrackTracker::TrackClassification::kIrqTime)
    maybe_name = "cpu.times.irq_ns";
  if (type == TrackTracker::TrackClassification::kSoftIrqTime)
    maybe_name = "cpu.times.softirq_ns";
  if (type == TrackTracker::TrackClassification::kCpuUtilization)
    maybe_name = base::StackString<255>("Cpu %u Util", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kCpuCapacity)
    maybe_name = base::StackString<255>("Cpu %u Cap", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kCpuNumberRunning)
    maybe_name = base::StackString<255>("Cpu %u Nr Running", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kCpuMaxFrequencyLimit)
    maybe_name = base::StackString<255>("Cpu %u Max Freq Limit", cpu).c_str();
  if (type == TrackTracker::TrackClassification::kCpuMinFrequencyLimit)
    maybe_name = base::StackString<255>("Cpu %u Min Freq Limit", cpu).c_str();

  TrackMapKey key;
  key.classification = type;
  key.dimensions_arg_set_id = dims_id;
  key.name = maybe_name.has_value()
                 ? std::make_optional(
                       context_->storage->InternString(maybe_name->c_str()))
                 : std::nullopt;

  auto it = tracks_.find(key);
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::CpuCounterTrackTable::Row row;
  row.ucpu = ucpu;
  row.machine_id = context_->machine_id();
  row.classification =
      context_->storage->InternString(GetClassification(type).c_str());
  row.dimensions = dims_id;
  if (key.name) {
    row.name = *key.name;
  }

  TrackId track_id =
      context_->storage->mutable_cpu_counter_track_table()->Insert(row).id;

  tracks_[key] = track_id;
  return track_id;
}

TrackId TrackTracker::LegacyInternCpuIdleStateTrack(uint32_t cpu,
                                                    StringId state) {
  auto ucpu = context_->cpu_tracker->GetOrCreateCpu(cpu);

  TrackTracker::Dimension::DimensionsVector dims;
  dims_.PushDimension(Dimension::Integer::kUcpu, ucpu.value, dims);
  dims_.PushDimension(Dimension::String::kCpuIdleState, state, dims);
  ArgSetId dims_id = dims_.Digest(dims);

  TrackClassification classification = TrackClassification::kCpuIdleState;

  auto it = tracks_.find({classification, dims_id});
  if (it != tracks_.end()) {
    return it->second;
  }

  std::string name =
      "cpuidle." + context_->storage->GetString(state).ToStdString();

  tables::CpuCounterTrackTable::Row row(
      context_->storage->InternString(name.c_str()));
  row.ucpu = ucpu;
  row.machine_id = context_->machine_id();
  row.classification = context_->storage->InternString(
      GetClassification(classification).c_str());
  row.dimensions = dims_id;

  TrackId track_id =
      context_->storage->mutable_cpu_counter_track_table()->Insert(row).id;

  tracks_[{classification, dims_id}] = track_id;
  return track_id;
}

TrackId TrackTracker::InternThreadCounterTrack(StringId name, UniqueTid utid) {
  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.name = name;
  key.dimensions_arg_set_id =
      dims_.AddDimension(Dimension::Integer::kUtid, utid);

  auto it = tracks_.find(key);
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::ThreadCounterTrackTable::Row row(name);
  row.utid = utid;
  row.machine_id = context_->machine_id();
  row.dimensions = key.dimensions_arg_set_id;
  row.classification = context_->storage->InternString(
      GetClassification(key.classification).c_str());

  TrackId track_id =
      context_->storage->mutable_thread_counter_track_table()->Insert(row).id;

  tracks_[key] = track_id;
  return track_id;
}

TrackId TrackTracker::InternProcessCounterTrack(StringId raw_name,
                                                UniquePid upid,
                                                StringId unit,
                                                StringId description) {
  const StringId name =
      context_->process_track_translation_table->TranslateName(raw_name);

  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.name = name;
  key.dimensions_arg_set_id =
      dims_.AddDimension(Dimension::Integer::kUpid, upid);

  auto it = tracks_.find(key);
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::ProcessCounterTrackTable::Row row(name);
  row.upid = upid;
  row.unit = unit;
  row.description = description;
  row.machine_id = context_->machine_id();
  row.classification = context_->storage->InternString(
      GetClassification(key.classification).c_str());
  row.dimensions = key.dimensions_arg_set_id;

  TrackId track_id =
      context_->storage->mutable_process_counter_track_table()->Insert(row).id;

  tracks_[key] = track_id;
  return track_id;
}

TrackId TrackTracker::LegacyInternIrqCounterTrack(TrackClassification type,
                                                  int32_t irq) {
  ArgSetId dims_id = dims_.AddDimension(Dimension::Integer::kIrq, irq);

  auto it = tracks_.find({type, dims_id});
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::IrqCounterTrackTable::Row row;
  row.irq = irq;
  row.machine_id = context_->machine_id();
  row.classification =
      context_->storage->InternString(GetClassification(type).c_str());
  row.dimensions = dims_id;

  if (type == TrackTracker::TrackClassification::kIrqCount)
    row.name = context_->storage->InternString("num_irq");

  TrackId track_id =
      context_->storage->mutable_irq_counter_track_table()->Insert(row).id;

  tracks_[{type, dims_id}] = track_id;

  return track_id;
}

TrackId TrackTracker::LegacyInternSoftirqCounterTrack(TrackClassification type,
                                                      int32_t softirq) {
  ArgSetId dims_id = dims_.AddDimension(Dimension::Integer::kSoftIrq, softirq);
  auto it = tracks_.find({type, dims_id});
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::SoftirqCounterTrackTable::Row row;
  row.softirq = softirq;
  row.machine_id = context_->machine_id();
  row.classification =
      context_->storage->InternString(GetClassification(type).c_str());
  row.dimensions = dims_id;

  if (type == TrackTracker::TrackClassification::kSoftirqCount)
    row.name = context_->storage->InternString("num_softirq");

  TrackId track_id =
      context_->storage->mutable_softirq_counter_track_table()->Insert(row).id;
  tracks_[{type, dims_id}] = track_id;

  return track_id;
}

TrackId TrackTracker::InternGpuCounterTrack(TrackClassification type,
                                            uint32_t gpu_id) {
  ArgSetId dims_id = dims_.AddDimension(Dimension::Integer::kGpu, gpu_id);

  auto it = tracks_.find({type, dims_id});
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::GpuCounterTrackTable::Row row;
  row.gpu_id = gpu_id;
  row.machine_id = context_->machine_id();
  row.dimensions = dims_id;
  row.classification =
      context_->storage->InternString(GetClassification(type).c_str());
  if (type == TrackTracker::TrackClassification::kGpuFrequency)
    row.name = context_->storage->InternString("gpufreq");

  TrackId track_id =
      context_->storage->mutable_gpu_counter_track_table()->Insert(row).id;

  tracks_[{type, dims_id}] = track_id;
  return track_id;
}

TrackId TrackTracker::LegacyInternLegacyEnergyCounterTrack(
    StringId name,
    int32_t consumer_id,
    StringId consumer_type,
    int32_t ordinal) {
  ArgSetId dims_id =
      dims_.AddDimension(Dimension::Integer::kEnergyConsumerId, consumer_id);

  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.dimensions_arg_set_id = dims_id;
  key.name = name;

  auto it = tracks_.find(key);
  if (it != tracks_.end()) {
    return it->second;
  }
  tables::EnergyCounterTrackTable::Row row(name);
  row.consumer_id = consumer_id;
  row.consumer_type = consumer_type;
  row.ordinal = ordinal;
  row.machine_id = context_->machine_id();
  row.dimensions = dims_id;
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kUnknown).c_str());

  TrackId track =
      context_->storage->mutable_energy_counter_track_table()->Insert(row).id;
  tracks_[key] = track;
  return track;
}

TrackId TrackTracker::LegacyInternLegacyEnergyPerUidCounterTrack(
    StringId name,
    int32_t consumer_id,
    int32_t uid) {
  TrackTracker::Dimension::DimensionsVector dims;
  dims_.PushDimension(Dimension::Integer::kEnergyConsumerId, consumer_id, dims);
  dims_.PushDimension(Dimension::Integer::kUid, uid, dims);
  ArgSetId dimensions_arg_set_id = dims_.Digest(dims);

  TrackMapKey key;
  key.classification = TrackClassification::kUnknown;
  key.dimensions_arg_set_id = dimensions_arg_set_id;
  key.name = name;

  auto it = tracks_.find(key);
  if (it != tracks_.end()) {
    return it->second;
  }

  tables::EnergyPerUidCounterTrackTable::Row row(name);
  row.consumer_id = consumer_id;
  row.uid = uid;
  row.machine_id = context_->machine_id();
  row.dimensions = dimensions_arg_set_id;
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kUnknown).c_str());

  TrackId track =
      context_->storage->mutable_energy_per_uid_counter_track_table()
          ->Insert(row)
          .id;
  tracks_[key] = track;
  return track;
}

TrackId TrackTracker::LegacyInternLinuxDeviceTrack(StringId name) {
  ArgSetId dims_id =
      dims_.AddDimension(Dimension::String::kLinuxDeviceName, name);

  if (auto it = tracks_.find({TrackClassification::kLinuxDevice, dims_id});
      it != tracks_.end()) {
    return it->second;
  }

  tables::LinuxDeviceTrackTable::Row row(name);
  row.dimensions = dims_id;
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kLinuxDevice).c_str());

  TrackId track =
      context_->storage->mutable_linux_device_track_table()->Insert(row).id;
  tracks_[{TrackClassification::kLinuxDevice, dims_id}] = track;
  return track;
}

TrackId TrackTracker::LegacyCreateGpuCounterTrack(StringId name,
                                                  uint32_t gpu_id,
                                                  StringId description,
                                                  StringId unit) {
  tables::GpuCounterTrackTable::Row row(name);
  row.gpu_id = gpu_id;
  row.description = description;
  row.unit = unit;
  row.machine_id = context_->machine_id();
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kUnknown).c_str());
  row.dimensions = dims_.AddDimension(Dimension::Integer::kGpu, gpu_id);

  return context_->storage->mutable_gpu_counter_track_table()->Insert(row).id;
}

TrackId TrackTracker::LegacyCreatePerfCounterTrack(
    StringId name,
    tables::PerfSessionTable::Id perf_session_id,
    uint32_t cpu,
    bool is_timebase) {
  TrackTracker::Dimension::DimensionsVector dims;
  dims_.PushDimension(Dimension::Integer::kUcpu, cpu, dims);
  dims_.PushDimension(Dimension::Integer::kPerfSessionId, perf_session_id.value,
                      dims);
  ArgSetId dims_id = dims_.Digest(dims);

  tables::PerfCounterTrackTable::Row row(name);
  row.perf_session_id = perf_session_id;
  row.cpu = cpu;
  row.is_timebase = is_timebase;
  row.dimensions = dims_id;
  row.classification = context_->storage->InternString(
      GetClassification(TrackClassification::kUnknown).c_str());
  row.machine_id = context_->machine_id();
  return context_->storage->mutable_perf_counter_track_table()->Insert(row).id;
}

TrackId TrackTracker::InternTrackForGroup(TrackTracker::Group group) {
  uint32_t group_idx = static_cast<uint32_t>(group);
  const std::optional<TrackId>& group_id = group_track_ids_[group_idx];
  if (group_id) {
    return *group_id;
  }

  StringId name_id = context_->storage->InternString(GetNameForGroup(group));
  TrackId track_id =
      InternTrack(TrackClassification::kUnknown, std::nullopt, name_id);
  group_track_ids_[group_idx] = track_id;
  return track_id;
}

}  // namespace trace_processor
}  // namespace perfetto
