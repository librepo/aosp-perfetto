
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

#include "src/trace_processor/importers/perf/perf_record_tokenizer.h"

#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include "local_perf_event.h"

#include "perfetto/base/status.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "src/trace_processor/importers/perf/attributes.h"
#include "src/trace_processor/importers/perf/mapping_tracker.h"
#include "src/trace_processor/importers/perf/perf_data_decoder.h"
#include "src/trace_processor/sorter/trace_sorter.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/profiler_tables_py.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace {

protos::pbzero::Profiling::CpuMode GetCpuMode(const perf_event_header& header) {
  switch ((header.misc & PERF_RECORD_MISC_CPUMODE_MASK)) {
    case PERF_RECORD_MISC_KERNEL:
      return protos::pbzero::Profiling::MODE_KERNEL;
    case PERF_RECORD_MISC_USER:
      return protos::pbzero::Profiling::MODE_USER;
    case PERF_RECORD_MISC_HYPERVISOR:
      return protos::pbzero::Profiling::MODE_HYPERVISOR;
    case PERF_RECORD_MISC_GUEST_KERNEL:
      return protos::pbzero::Profiling::MODE_GUEST_KERNEL;
    case PERF_RECORD_MISC_GUEST_USER:
      return protos::pbzero::Profiling::MODE_GUEST_USER;
    default:
      return protos::pbzero::Profiling::MODE_UNKNOWN;
  }
}

protos::pbzero::Profiling::CpuMode PerfCallchainContextToCpuMode(uint64_t ip) {
  switch (ip) {
    case PERF_CONTEXT_HV:
      return protos::pbzero::Profiling::MODE_HYPERVISOR;
    case PERF_CONTEXT_KERNEL:
      return protos::pbzero::Profiling::MODE_KERNEL;
    case PERF_CONTEXT_USER:
      return protos::pbzero::Profiling::MODE_USER;
    case PERF_CONTEXT_GUEST_KERNEL:
      return protos::pbzero::Profiling::MODE_GUEST_KERNEL;
    case PERF_CONTEXT_GUEST_USER:
      return protos::pbzero::Profiling::MODE_GUEST_USER;
    case PERF_CONTEXT_GUEST:
    default:
      return protos::pbzero::Profiling::MODE_UNKNOWN;
  }
}

bool IsPerfContextMark(uint64_t ip) {
  return ip >= PERF_CONTEXT_MAX;
}

}  // namespace

util::Status PerfRecordTokenizer::ParseRecord(
    const PerfRecordData& record_data) {
  switch (record_data.header.type) {
    case PERF_RECORD_SAMPLE:
      RETURN_IF_ERROR(ParseSample(record_data));
      break;

    case PERF_RECORD_MMAP:
      RETURN_IF_ERROR(ParseMmap(record_data));
      break;

    case PERF_RECORD_MMAP2:
      RETURN_IF_ERROR(ParseMmap2(record_data));
      break;

    default:
      break;
  }
  return base::OkStatus();
}

util::Status PerfRecordTokenizer::ParseMmap(const PerfRecordData& record_data) {
  MappingTracker::Mapping mapping;
  PerfDataDecoder decoder(record_data.payload);
  if (!ParseCommonMmapFields(decoder, mapping) ||
      !decoder.ReadCString(mapping.filename)) {
    return base::ErrStatus("Failed to parse MMAP record");
  }

  mappings_.AddMapping(GetCpuMode(record_data.header), mapping);
  return util::OkStatus();
}

util::Status PerfRecordTokenizer::ParseMmap2(
    const PerfRecordData& record_data) {
  MappingTracker::Mapping mapping;

  PerfDataDecoder decoder(record_data.payload);
  if (!ParseCommonMmapFields(decoder, mapping)) {
    return base::ErrStatus("Failed to parse MMAP2 record");
  }

  if (record_data.header.misc & PERF_RECORD_MISC_MMAP_BUILD_ID) {
    uint8_t build_id_size;
    uint8_t reserved_1;
    uint16_t reserved_2;
    ::protozero::ConstChars build_id_buf;
    if (!decoder.ReadInteger(build_id_size) ||
        !decoder.ReadInteger(reserved_1) || !decoder.ReadInteger(reserved_2) ||
        !decoder.ReadChars(20, build_id_buf)) {
      return base::ErrStatus("Failed to parse MMAP2 record");
    }
    if (build_id_size > 20) {
      return base::ErrStatus(
          "Invalid build_id_size in MMAP2 record. Expected <= 20m but found "
          "%" PRIu8,
          build_id_size);
    }
    build_id_buf.size = build_id_size;
    mapping.build_id = build_id_buf.ToStdString();
  } else {
    uint32_t maj, min;
    uint64_t ino, ino_generation;
    if (!decoder.ReadInteger(maj) || !decoder.ReadInteger(min) ||
        !decoder.ReadInteger(ino) || !decoder.ReadInteger(ino_generation)) {
      return base::ErrStatus("Failed to parse MMAP2 record");
    }
  }

  uint32_t prot, flags;
  if (!decoder.ReadInteger(prot) || !decoder.ReadInteger(flags) ||
      !decoder.ReadCString(mapping.filename)) {
    return base::ErrStatus("Failed to parse MMAP record");
  }

  mappings_.AddMapping(GetCpuMode(record_data.header), mapping);
  return util::OkStatus();
}

bool PerfRecordTokenizer::ParseCommonMmapFields(
    PerfDataDecoder& decoder,
    MappingTracker::Mapping& mapping) {
  return decoder.ReadInteger(mapping.pid) && decoder.ReadInteger(mapping.tid) &&
         decoder.ReadInteger(mapping.addr) &&
         decoder.ReadInteger(mapping.len) && decoder.ReadInteger(mapping.pgoff);
}

util::Status PerfRecordTokenizer::ParseSample(const PerfRecordData& data) {
  PerfDataDecoder decoder(data.payload);
  PerfRecord perf_record;
  perf_record.cpu_mode = GetCpuMode(data.header);

  uint64_t sample_type = attributes_.common_sample_type();
  bool found_id = false;
  const perf_event_attr* attr = nullptr;

  if (sample_type & PERF_SAMPLE_IDENTIFIER) {
    if (!decoder.ReadInteger(perf_record.id)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_IDENTIFIER field");
    }
    found_id = true;
    attr = attributes_.Find(perf_record.id);
    if (!attr) {
      return base::ErrStatus("No attr for sample_id: %" PRIu64, perf_record.id);
    }
    sample_type = attr->sample_type;
  }

  std::optional<uint64_t> ip;
  if (sample_type & PERF_SAMPLE_IP) {
    uint64_t tmp;
    if (!decoder.ReadInteger(tmp)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_IP field");
    }
    ip = tmp;
  }

  if (!(sample_type & PERF_SAMPLE_TID)) {
    return base::ErrStatus(
        "Can not parse samples with no PERF_SAMPLE_TID field");
  }
  if (!decoder.ReadInteger(perf_record.pid) ||
      !decoder.ReadInteger(perf_record.tid)) {
    return base::ErrStatus("Failed to read PERF_SAMPLE_TID field");
  }

  if (!(sample_type & PERF_SAMPLE_TIME)) {
    return base::ErrStatus(
        "Can not parse samples with no PERF_SAMPLE_TIME field");
  }
  {
    uint64_t time;
    if (!decoder.ReadInteger(time)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_TIME field");
    }
    perf_record.timestamp = static_cast<int64_t>(time);
  }

  if (sample_type & PERF_SAMPLE_ADDR) {
    uint64_t unused;
    if (!decoder.ReadInteger(unused)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_ADDR field");
    }
  }

  if (sample_type & PERF_SAMPLE_ID) {
    uint64_t new_id;
    if (!decoder.ReadInteger(new_id)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_ID field");
    }

    if (!found_id) {
      perf_record.id = new_id;
      attr = attributes_.Find(perf_record.id);
      if (!attr) {
        return base::ErrStatus("No attr for sample_id: %" PRIu64,
                               perf_record.id);
      }
      sample_type = attr->sample_type;
    } else if (new_id != perf_record.id) {
      return base::ErrStatus("Mismatching ids in sample. %" PRIu64
                             " and %" PRIu64,
                             perf_record.id, new_id);
    }
  }

  if (sample_type & PERF_SAMPLE_STREAM_ID) {
    uint64_t stream_id;
    if (!decoder.ReadInteger(stream_id)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_STREAM_ID field");
    }
  }

  if (sample_type & PERF_SAMPLE_CPU) {
    uint32_t unused;
    if (!decoder.ReadInteger(perf_record.cpu) || !decoder.ReadInteger(unused)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_CPU field");
    }
  } else {
    // TODO: Is this supposed to happen? Should cpu be set elsewhere?
    perf_record.cpu = 0;
  }

  if (sample_type & PERF_SAMPLE_PERIOD) {
    perf_record.period.emplace(0);
    if (!decoder.ReadInteger(*perf_record.period)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_PERIOD field");
    }
  }

  if (sample_type & PERF_SAMPLE_READ) {
    if (!attr) {
      return base::ErrStatus(
          "No attr available to read PERF_SAMPLE_READ field");
    }
    if (!ParseSampleRead(decoder, attr->read_format, perf_record.read)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_READ field");
    }
  }

  if (sample_type & PERF_SAMPLE_CALLCHAIN) {
    std::vector<PerfFrame> callchain;
    if (!ParseSampleCallchain(decoder, perf_record.cpu_mode, callchain)) {
      return base::ErrStatus("Failed to read PERF_SAMPLE_CALLCHAIN field");
    }
    perf_record.callsite_id =
        callsites_.AddCallchain(perf_record.pid, callchain);
  } else if (ip) {
    perf_record.callsite_id =
        callsites_.AddCallchain(perf_record.pid, {{*ip, perf_record.cpu_mode}});
  }

  context_.sorter->PushPerfRecord(std::move(perf_record));

  return util::OkStatus();
}

bool PerfRecordTokenizer::ParseSampleCallchain(
    PerfDataDecoder& decoder,
    protos::pbzero::Profiling::CpuMode cpu_mode,
    std::vector<PerfFrame>& out) {
  uint64_t nr;
  if (!decoder.ReadInteger(nr)) {
    return false;
  }

  std::vector<PerfFrame> frames;
  frames.reserve(nr);
  for (; nr != 0; --nr) {
    uint64_t ip;
    if (!decoder.ReadInteger(ip)) {
      return false;
    }
    if (IsPerfContextMark(ip)) {
      cpu_mode = PerfCallchainContextToCpuMode(ip);
      continue;
    }
    frames.push_back({ip, cpu_mode});
  }

  out = std::move(frames);
  return true;
}

bool PerfRecordTokenizer::ParseSampleRead(
    PerfDataDecoder& decoder,
    uint64_t read_format,
    std::vector<PerfRecord::ReadGroup>& out) {
  uint64_t value_or_nr;

  if (!decoder.ReadInteger(value_or_nr)) {
    return false;
  }

  if (read_format & PERF_FORMAT_TOTAL_TIME_ENABLED) {
    uint64_t total_time_enabled;
    if (!decoder.ReadInteger(total_time_enabled)) {
      return false;
    }
  }

  if (read_format & PERF_FORMAT_TOTAL_TIME_RUNNING) {
    uint64_t total_time_running;
    if (!decoder.ReadInteger(total_time_running)) {
      return false;
    }
  }

  if (read_format & PERF_FORMAT_GROUP) {
    return ParseSampleReadGroup(decoder, read_format, value_or_nr, out);
  }

  std::optional<uint64_t> event_id;
  if (read_format & PERF_FORMAT_ID) {
    event_id.emplace(0);
    if (!decoder.ReadInteger(*event_id)) {
      return false;
    }
  }

  if (read_format & PERF_FORMAT_LOST) {
    uint64_t lost;
    if (!decoder.ReadInteger(lost)) {
      return false;
    }
  }

  out.push_back({event_id, value_or_nr});

  return true;
}

bool PerfRecordTokenizer::ParseSampleReadGroup(
    PerfDataDecoder& decoder,
    uint64_t read_format,
    uint64_t num_records,
    std::vector<PerfRecord::ReadGroup>& out) {
  out.resize(num_records);
  for (auto& read : out) {
    if (!decoder.ReadInteger(read.value)) {
      return false;
    }

    if (read_format & PERF_FORMAT_ID) {
      read.event_id.emplace(0);
      if (!decoder.ReadInteger(*read.event_id)) {
        return false;
      }
    }

    if (read_format & PERF_FORMAT_LOST) {
      uint64_t lost;
      if (!decoder.ReadInteger(lost)) {
        return false;
      }
    }
  }

  return true;
}

std::optional<tables::StackProfileCallsiteTable::Id>
CallsiteTracker::AddCallchain(uint32_t pid,
                              const std::vector<PerfFrame>& callchain) {
  if (callchain.empty()) {
    return std::nullopt;
  }
  Node* node = &root_;
  for (auto it = callchain.rbegin(); it != callchain.rend(); ++it) {
    node = GetOrCreateChild(node, InsertFrame(pid, *it));
  }

  return node->callsite_id;
}

CallsiteTracker::Node* CallsiteTracker::GetOrCreateChild(
    Node* parent,
    tables::StackProfileFrameTable::Id frame_id) {
  auto it = parent->children_.find(frame_id);
  if (it == parent->children_.end()) {
    bool parent_is_root = (parent == &root_);
    tables::StackProfileCallsiteTable::Row callsite;
    uint32_t depth = parent_is_root ? 0 : parent->depth + 1;
    std::optional<tables::StackProfileCallsiteTable::Id> parent_callsite_id =
        parent_is_root ? std::nullopt : std::make_optional(parent->callsite_id);
    callsite.frame_id = frame_id;
    auto callsite_id = context_.storage->mutable_stack_profile_callsite_table()
                           ->Insert({depth, parent_callsite_id, frame_id})
                           .id;
    it = parent->children_.emplace(parent, frame_id, callsite_id, depth).first;
  }
  return const_cast<Node*>(&*it);
}

tables::StackProfileFrameTable::Id CallsiteTracker::InsertFrame(
    uint32_t pid,
    const PerfFrame& frame) {
  auto mapping_id = mappings_.FindMapping(pid, frame);
  uint64_t rel_pc = frame.ip;
  if (mapping_id) {
    auto mapping =
        *context_.storage->stack_profile_mapping_table().FindById(*mapping_id);
    rel_pc = frame.ip - static_cast<uint64_t>(mapping.start()) +
             static_cast<uint64_t>(mapping.exact_offset()) +
             static_cast<uint64_t>(mapping.load_bias());
  } else {
    mapping_id = GetDummyMapping();
  }

  if (auto frame_id = frames_index_.Find({*mapping_id, rel_pc}); frame_id) {
    return *frame_id;
  }

  auto frame_id = context_.storage->mutable_stack_profile_frame_table()
                      ->Insert({context_.storage->InternString(""), *mapping_id,
                                static_cast<int64_t>(rel_pc)})
                      .id;
  frames_index_.Insert({*mapping_id, rel_pc}, frame_id);
  return frame_id;
}

tables::StackProfileMappingTable::Id CallsiteTracker::GetDummyMapping() {
  if (!dummy_mapping_) {
    dummy_mapping_ = context_.storage->mutable_stack_profile_mapping_table()
                         ->Insert({context_.storage->InternString(""), 0, 0, 0,
                                   0, 0, context_.storage->InternString("")})
                         .id;
  }
  return *dummy_mapping_;
}

}  // namespace trace_processor
}  // namespace perfetto
