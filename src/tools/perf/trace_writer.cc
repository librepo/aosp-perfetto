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

#include "src/tools/perf/trace_writer.h"
#include <linux/perf_event.h>
#include <cstdint>
#include <memory>

#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/common/perf_events.pbzero.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_packet.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/trace_packet_defaults.pbzero.h"

namespace perfetto {
namespace tools {
namespace perf {
namespace {
using ::perfetto::protos::pbzero::BuiltinClock;
using ::perfetto::protos::pbzero::PerfEvents;
using ::perfetto::protos::pbzero::Trace;
using ::perfetto::protos::pbzero::TracePacket;
using ::perfetto::protos::pbzero::TracePacketDefaults;

PerfEvents::Counter GetSoftwareCounter(uint64_t config) {
  switch (config) {
    case PERF_COUNT_SW_CPU_CLOCK:
      return PerfEvents::SW_CPU_CLOCK;
    case PERF_COUNT_SW_TASK_CLOCK:
      return PerfEvents::SW_TASK_CLOCK;
    case PERF_COUNT_SW_PAGE_FAULTS:
      return PerfEvents::SW_PAGE_FAULTS;
    case PERF_COUNT_SW_CONTEXT_SWITCHES:
      return PerfEvents::SW_CONTEXT_SWITCHES;
    case PERF_COUNT_SW_CPU_MIGRATIONS:
      return PerfEvents::SW_CPU_MIGRATIONS;
    case PERF_COUNT_SW_PAGE_FAULTS_MIN:
      return PerfEvents::SW_PAGE_FAULTS_MIN;
    case PERF_COUNT_SW_PAGE_FAULTS_MAJ:
      return PerfEvents::SW_PAGE_FAULTS_MAJ;
    case PERF_COUNT_SW_ALIGNMENT_FAULTS:
      return PerfEvents::SW_ALIGNMENT_FAULTS;
    case PERF_COUNT_SW_EMULATION_FAULTS:
      return PerfEvents::SW_EMULATION_FAULTS;
    case PERF_COUNT_SW_DUMMY:
      return PerfEvents::SW_DUMMY;
    default:
      return PerfEvents::UNKNOWN_COUNTER;
  }
}

PerfEvents::Counter GetHardwareCounter(uint64_t config) {
  switch (config) {
    case PERF_COUNT_HW_CPU_CYCLES:
      return PerfEvents::HW_CPU_CYCLES;
    case PERF_COUNT_HW_INSTRUCTIONS:
      return PerfEvents::HW_INSTRUCTIONS;
    case PERF_COUNT_HW_CACHE_REFERENCES:
      return PerfEvents::HW_CACHE_REFERENCES;
    case PERF_COUNT_HW_CACHE_MISSES:
      return PerfEvents::HW_CACHE_MISSES;
    case PERF_COUNT_HW_BRANCH_INSTRUCTIONS:
      return PerfEvents::HW_BRANCH_INSTRUCTIONS;
    case PERF_COUNT_HW_BRANCH_MISSES:
      return PerfEvents::HW_BRANCH_MISSES;
    case PERF_COUNT_HW_BUS_CYCLES:
      return PerfEvents::HW_BUS_CYCLES;
    case PERF_COUNT_HW_STALLED_CYCLES_FRONTEND:
      return PerfEvents::HW_STALLED_CYCLES_FRONTEND;
    case PERF_COUNT_HW_STALLED_CYCLES_BACKEND:
      return PerfEvents::HW_STALLED_CYCLES_BACKEND;
    case PERF_COUNT_HW_REF_CPU_CYCLES:
      return PerfEvents::HW_REF_CPU_CYCLES;
    default:
      return PerfEvents::UNKNOWN_COUNTER;
  }
}

void SetEvent(const perf_event_attr& attr,
              const std::string& name,
              PerfEvents::Timebase* timebase) {
  switch (attr.type) {
    case PERF_TYPE_HARDWARE:
      timebase->set_counter(GetHardwareCounter(attr.config));
      break;
    case PERF_TYPE_SOFTWARE:
      timebase->set_counter(GetSoftwareCounter(attr.config));
      break;
    case PERF_TYPE_TRACEPOINT:
      timebase->set_tracepoint()->set_name(name);
      break;
    case PERF_TYPE_HW_CACHE:
      timebase->set_counter(PerfEvents::UNKNOWN_COUNTER);
      break;
    case PERF_TYPE_RAW: {
      auto* raw = timebase->set_raw_event();
      raw->set_type(attr.type);
      raw->set_config(attr.config);
      raw->set_config1(attr.config1);
      raw->set_config2(attr.config2);
    }

    break;
    case PERF_TYPE_BREAKPOINT:
      timebase->set_counter(PerfEvents::UNKNOWN_COUNTER);
      break;
  }
}

}  // namespace

TraceWriter::TraceWriter(const PerfFile* file, Trace* trace)
    : file_(*file), trace_(*trace), tracker_(this) {
  PERFETTO_CHECK(file);
  PERFETTO_CHECK(trace);

  for (const perf_event_attr* attr : file->attributes().attrs()) {
    std::optional<std::string> maybe_name = file->GetCounterName(attr);
    std::string name = maybe_name ? *maybe_name : std::string("[unknown]");
    if (!(attr->sample_type & PERF_SAMPLE_TID)) {
      PERFETTO_ELOG("Samples for %s are missing TID information", name.c_str());
    }

    if (!(attr->sample_type & PERF_SAMPLE_CPU)) {
      PERFETTO_ELOG("Samples for %s are missing CPU information", name.c_str());
    }
  }
}

base::Status TraceWriter::PerfSample(protos::PerfSample input) {
  if (!input.has_sample_id() && !input.has_id()) {
    return base::ErrStatus("Sample has no id");
  }

  const uint64_t sample_id =
      input.has_sample_id() ? input.sample_id() : input.id();
  EventStream* stream = tracker_.GetStream(
      input.has_sample_id() ? input.sample_id() : input.id());
  if (!stream) {
    return base::ErrStatus("No attr for sample_id: %" PRIu64, sample_id);
  }

  TracePacket* packet = stream->AddPacket();
  packet->set_timestamp(input.time());

  auto* sample = packet->set_perf_sample();

  sample->set_pid(input.pid());
  sample->set_tid(input.tid());
  sample->set_cpu(input.cpu());

  auto callsite = stream->InternCallsite(input);
  if (!callsite.ok()) {
    return callsite.status();
  }
  sample->set_callstack_iid(*callsite);

  if (input.has_read()) {
    switch (input.read().group_or_id_case()) {
      case protos::PerfSample_Read::GROUP_OR_ID_NOT_SET:
      case protos::PerfSample_Read::kGroup:
      case protos::PerfSample_Read::kId:
        return base::ErrStatus("Not implemented. TraceWriter::PerfSample");
      case protos::PerfSample_Read::kGroupWithIds:
        for (const auto& v : input.read().group_with_ids().value()) {
          // Group leader
          if (v.id() == sample_id) {
            sample->set_timebase_count(v.value());
            continue;
          }

          std::optional<uint64_t> iid = stream->InternAdditionalCounter(v.id());
          if (!iid) {
            return base::ErrStatus(
                "Could not determine counter name for sample_id %" PRIu64,
                v.id());
          }
          auto* counter = sample->add_additional_counter();
          counter->set_iid(*iid);
          counter->set_value(v.value());
        }
        break;
    }
  } else if (input.has_period()) {
    sample->set_timebase_count(
        stream->UpdateTimebaseCountFromDelta(input.period()));
  }

  stream->WriteInternData(packet);

  return base::OkStatus();
}

base::Status TraceWriter::Mmap(protos::Mmap) {
  return base::OkStatus();
}

base::Status TraceWriter::Mmap2(protos::Mmap2) {
  return base::OkStatus();
}

void TraceWriter::ReportPidMissingMapping(uint32_t pid) {
  // This can be quite verbose. Only log once per pid
  if (pid_missing_mappings_.emplace(pid).second) {
    PERFETTO_ELOG("Mapping missing for pid %" PRIu32, pid);
  }
}

base::StatusOr<std::vector<profiling::Interned<profiling::Frame>>>
TraceWriter::EventStream::CreateCallstack(
    const protos::PerfSample& sample) const {
  std::vector<profiling::Interned<profiling::Frame>> frames;
  if (!sample.has_pid()) {
    return base::ErrStatus("Can not find mapping; sample is missing pid.");
  }

  auto map_it = outer_.maps_.find(sample.pid());
  if (map_it == outer_.maps_.end()) {
    outer_.ReportPidMissingMapping(sample.pid());
    return std::move(frames);
  }

  frames.reserve(static_cast<size_t>(sample.ips_size()));
  for (uint64_t ip : sample.ips()) {
    frames.push_back(map_it->second.InternFrame(ip));
  }

  if (frames.empty()) {
    frames.push_back(map_it->second.InternFrame(sample.ip()));
  }

  return std::move(frames);
}

base::StatusOr<uint64_t> TraceWriter::EventStream::InternCallsite(
    const protos::PerfSample& sample) {
  if (!sample.has_ip() || sample.ips_size() == 0) {
    auto* node = outer_.callstacks_.CreateCallsite({});
    dirty_nodes_.push_back(node);
    return node->id();
  }

  auto stack = CreateCallstack(sample);
  if (!stack.ok()) {
    return stack.status();
  }

  auto* node = outer_.callstacks_.CreateCallsite(*stack);
  dirty_nodes_.push_back(node);
  return node->id();
}

TraceWriter::Maps::Maps(TraceWriter* outer) : outer_(*outer) {
  PERFETTO_CHECK(outer);
}

profiling::Interned<profiling::Frame> TraceWriter::Maps::InternFrame(
    uint64_t ip) {
  unwindstack::FrameData location;
  std::string build_id = "";
  location.rel_pc = ip;
  return outer_.callstacks_.InternCodeLocation(location, build_id);
}

TraceWriter::EventStreamTracker::EventStreamTracker(TraceWriter* outer)
    : outer_(*outer), next_sequence_id_(42) {
  PERFETTO_CHECK(outer);
}

TraceWriter::EventStream* TraceWriter::EventStreamTracker::GetStream(
    uint64_t sample_id) {
  if (auto it = id_mappings_.find(sample_id); it != id_mappings_.end()) {
    return it->second;
  }

  const perf_event_attr* attr = outer_.file_.attributes().Find(sample_id);
  if (!attr) {
    return nullptr;
  }

  auto stream_it = streams_.find(attr);
  if (stream_it == streams_.end()) {
    stream_it = streams_.emplace(attr, CreateEventStream(attr)).first;
  }

  return id_mappings_.emplace(sample_id, stream_it->second.get()).first->second;
}

std::unique_ptr<TraceWriter::EventStream>
TraceWriter::EventStreamTracker::CreateEventStream(
    const perf_event_attr* attr) {
  auto stream = std::make_unique<EventStream>(&outer_, next_sequence_id_++);
  auto* defaults = stream->AddPacket()->set_trace_packet_defaults();
  // Can only set this clock type if we are appending to an existing trace.
  // Otherwise we will get clock sync errors as we will not have clock
  // snapshots.
  if (outer_.append_to_trace_) {
    defaults->set_timestamp_clock_id(
        ::perfetto::protos::pbzero::BUILTIN_CLOCK_MONOTONIC);
  }
  auto* timebase = defaults->set_perf_sample_defaults()->set_timebase();

  if (attr->freq) {
    timebase->set_frequency(attr->sample_freq);
  } else {
    timebase->set_period(attr->sample_period);
  }

  std::optional<std::string> name = outer_.file_.GetCounterName(attr);
  if (name) {
    timebase->set_name(*name);
  } else {
    name = "";
  }

  SetEvent(*attr, *name, timebase);

  return stream;
}

TraceWriter::EventStream::EventStream(TraceWriter* outer, uint32_t sequence_id)
    : outer_(*outer),
      sequence_id_(sequence_id),
      additional_counter_interner_(outer) {
  PERFETTO_CHECK(outer);
  TracePacket* packet = outer_.trace_.add_packet();
  packet->set_trusted_packet_sequence_id(sequence_id_);
  packet->set_first_packet_on_sequence(true);
  packet->set_sequence_flags(TracePacket::SEQ_INCREMENTAL_STATE_CLEARED);
}

TracePacket* TraceWriter::EventStream::AddPacket() {
  TracePacket* packet = outer_.trace_.add_packet();
  packet->set_trusted_packet_sequence_id(sequence_id_);
  packet->set_sequence_flags(TracePacket::SEQ_NEEDS_INCREMENTAL_STATE);
  return packet;
}

std::optional<uint64_t> TraceWriter::EventStream::InternAdditionalCounter(
    uint64_t sample_id) {
  return additional_counter_interner_.InternAdditionalCounter(sample_id);
}

void TraceWriter::EventStream::WriteInternData(
    ::perfetto::protos::pbzero::TracePacket* packet) {
  auto* interned_data = packet->set_interned_data();

  for (auto* node : dirty_nodes_) {
    interning_output_.WriteCallstack(node, &outer_.callstacks_, interned_data);
  }
  dirty_nodes_.clear();

  additional_counter_interner_.Write(interned_data);
}

TraceWriter::AdditionalCounterInterner::AdditionalCounterInterner(
    TraceWriter* outer)
    : outer_(*outer) {}

std::optional<uint64_t>
TraceWriter::AdditionalCounterInterner::InternAdditionalCounter(
    uint64_t sample_id) {
  auto iids_it = iids_.find(sample_id);
  if (iids_it != iids_.end()) {
    return iids_it->second;
  }
  const perf_event_attr* attr = outer_.file_.attributes().Find(sample_id);
  if (!attr) {
    return std::nullopt;
  }

  auto attr_it = attrs_.find(attr);
  if (attr_it != attrs_.end()) {
    iids_.emplace(sample_id, attr_it->second);
    return attr_it->second;
  }

  std::optional<std::string> name = outer_.file_.GetCounterName(attr);
  if (!name) {
    return std::nullopt;
  }
  uint64_t iid = next_iid_++;

  attrs_.emplace(attr, iid);
  iids_.emplace(sample_id, iid);

  dirty_values_.emplace_back(iid, attr->type, *name);

  return iid;
}

void TraceWriter::AdditionalCounterInterner::Write(
    ::perfetto::protos::pbzero::InternedData* out) {
  for (const auto& entry : dirty_values_) {
    auto* counter = out->add_additional_perf_counter();
    counter->set_iid(std::get<0>(entry));
    counter->set_type(std::get<1>(entry));
    counter->set_name(std::get<2>(entry));
  }
  dirty_values_.clear();
}

}  // namespace perf
}  // namespace tools
}  // namespace perfetto
