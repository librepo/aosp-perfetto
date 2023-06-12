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

#include "src/tools/perf/features.h"
#include <ctime>
#include <utility>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/string_utils.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "src/tools/perf/perf_file_constants.h"
#include "src/tools/perf/perf_file_reader.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace tools {
namespace perf {
namespace {
base::Status ParseBuildId(PerfFileReader& reader,
                          protos::HeaderBuildId& proto) {
  RecordReader record_reader(&reader);
  while (record_reader.has_more_records()) {
    RETURN_IF_ERROR(record_reader.NextRecord());
    auto* e = proto.add_event();
    pid_t pid;
    RETURN_IF_ERROR(record_reader.ReadValue(pid));
    e->set_pid(pid);
    std::vector<char> buf;
    buf.resize(24);
    RETURN_IF_ERROR(record_reader.ReadVector(buf));
    e->mutable_build_id()->assign(buf.data(), buf.size());
    buf.resize(record_reader.bytes_left());
    if (buf.empty()) {
      return base::ErrStatus("Invalid filename size for build_id");
    }
    RETURN_IF_ERROR(record_reader.ReadVector(buf));
    if (buf.back() == '\0') {
      e->set_filename(buf.data());
    } else {
      e->set_filename(buf.data(), buf.size());
    }
  }
  return base::OkStatus();
}

base::Status ParseEventDescriptor(PerfFileReader& reader,
                                  protos::HeaderEventDescriptor& proto) {
  struct {
    uint32_t nr;
    uint32_t attr_size;
  } header;

  RETURN_IF_ERROR(reader.ReadValue(header));
  for (uint32_t i = 0; i != header.nr; ++i) {
    auto* e = proto.add_event();
    perf_event_attr attr;
    RETURN_IF_ERROR(reader.ReadPerfEventAttr(attr, header.attr_size));
    bin::FillProto(attr, *e->mutable_attr());

    uint32_t nr_ids;
    RETURN_IF_ERROR(reader.ReadValue(nr_ids));

    std::string event_string;
    RETURN_IF_ERROR(reader.ReadPerfHeaderString(event_string));
    e->set_event_string(event_string);

    std::vector<uint64_t> ids;
    ids.resize(nr_ids);
    RETURN_IF_ERROR(reader.ReadVector(ids));
    for (uint64_t id : ids) {
      e->add_id(id);
    }
  }
  return base::OkStatus();
}

class SimpleperfMetaInfo {
 public:
  static base::Status Parse(PerfFileReader& reader,
                            protos::SimpleperfMetaInfo& proto) {
    std::vector<char> buffer;
    buffer.resize(reader.bytes_left());
    RETURN_IF_ERROR(reader.ReadVector(buffer));
    for (auto it = buffer.begin(); it != buffer.end();) {
      auto end = std::find(it, buffer.end(), '\0');
      if (end == buffer.end()) {
        return base::ErrStatus("Failed to read key from Simpleperf MetaInfo");
      }
      std::string key(it, end);
      it = end;
      ++it;
      if (it == buffer.end()) {
        return base::ErrStatus("Missing value in Simpleperf MetaInfo");
      }
      end = std::find(it, buffer.end(), '\0');
      if (end == buffer.end()) {
        return base::ErrStatus("Failed to read value from Simpleperf MetaInfo");
      }
      std::string value(it, end);
      it = end;
      ++it;

      ParseEntry(std::make_pair(std::move(key), std::move(value)), proto);
    }
    return base::OkStatus();
  }

 private:
  static constexpr char kEventTypeInfoKey[] = "event_type_info";

  static base::Status ParseEntry(std::pair<std::string, std::string> entry,
                                 protos::SimpleperfMetaInfo& proto) {
    if (entry.first == kEventTypeInfoKey) {
      return ParseEventTypeInfo(std::move(entry.second), proto);
    }

    auto* e = proto.add_entry();
    e->set_key(std::move(entry.first));
    e->set_value(std::move(entry.second));
    return base::OkStatus();
  }

  static base::Status ParseEventTypeInfo(std::string value,
                                         protos::SimpleperfMetaInfo& proto) {
    for (const auto& line : base::SplitString(value, "\n")) {
      auto tokens = base::SplitString(line, ",");
      if (tokens.size() != 3) {
        return base::ErrStatus("Invalid event_type_info: '%s'", line.c_str());
      }

      std::optional<uint32_t> type = base::StringToUInt32(tokens[1]);
      if (!type) {
        return base::ErrStatus("Could not parse type in event_type_info: '%s'",
                               tokens[1].c_str());
      }
      std::optional<uint64_t> config = base::StringToUInt64(tokens[2]);
      if (!config) {
        return base::ErrStatus(
            "Could not parse config in event_type_info: '%s'",
            tokens[2].c_str());
      }

      auto* e = proto.add_event_type_info();
      e->set_type(*type);
      e->set_config(*config);
      e->set_name(std::move(tokens[0]));
    }

    return base::OkStatus();
  }
};

}  // namespace

base::Status Features::Parse(PerfFileReader& reader) {
  for (const auto& f : reader.feature_sections()) {
    RETURN_IF_ERROR(reader.Seek(f.second));
    RETURN_IF_ERROR(ParseSection(f.first, reader));
  }
  return base::OkStatus();
}

base::Status Features::ParseSection(protos::FeatureId id,
                                    PerfFileReader& reader) {
  switch (id) {
    case protos::FEATURE_RESERVED:
    case protos::FEATURE_TRACING_DATA:
      break;
    case protos::FEATURE_BUILD_ID:
      return ParseBuildId(reader, *features_.mutable_build_id());
    case protos::FEATURE_HOSTNAME:
    case protos::FEATURE_OS_RELEASE:
    case protos::FEATURE_VERSION:
    case protos::FEATURE_ARCH:
    case protos::FEATURE_NR_CPUS:
    case protos::FEATURE_CPU_DESC:
    case protos::FEATURE_CPU_ID:
    case protos::FEATURE_TOTAL_MEM:
    case protos::FEATURE_CMD_LINE:
      break;
    case protos::FEATURE_EVENT_DESC:
      return ParseEventDescriptor(reader,
                                  *features_.mutable_event_descriptor());
    case protos::FEATURE_CPU_TOPOLOGY:
    case protos::FEATURE_NUMA_TOPOLOGY:
    case protos::FEATURE_BRANCH_STACK:
    case protos::FEATURE_PMU_MAPPINGS:
    case protos::FEATURE_GROUP_DESC:
    case protos::FEATURE_AUX_TRACE:
    case protos::FEATURE_STAT:
    case protos::FEATURE_CACHE:
    case protos::FEATURE_SAMPLE_TIME:
    case protos::FEATURE_SAMPLE_TOPOLOGY:
    case protos::FEATURE_CLOCK_ID:
    case protos::FEATURE_DIR_FORMAT:
    case protos::FEATURE_BPF_PROG_INFO:
    case protos::FEATURE_BPF_BTF:
    case protos::FEATURE_COMPRESSED:
    case protos::FEATURE_CPU_PUM_CAPS:
    case protos::FEATURE_CLOCK_DATA:
    case protos::FEATURE_HYBRID_TOPOLOGY:
    case protos::FEATURE_PMU_CAPS:
      break;
    case protos::FEATURE_SIMPLEPERF_META_INFO:
      return SimpleperfMetaInfo::Parse(
          reader, *features_.mutable_simpleperf_meta_info());
    case protos::FEATURE_UNKNOWN:
      break;
  }

  return base::OkStatus();
}

void Features::FillProto(protos::Features& features) const {
  features = features_;
}

}  // namespace perf
}  // namespace tools
}  // namespace perfetto
