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

#include "src/trace_processor/importers/perf/features.h"

#include <utility>
#include "perfetto/base/logging.h"
#include "perfetto/base/status.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "src/trace_processor/importers/perf/perf_data_decoder.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {
namespace {

util::Status ParseEventTypeInfo(std::string value, SimpleperfMetaInfo& out) {
  for (const auto& line : base::SplitString(value, "\n")) {
    auto tokens = base::SplitString(line, ",");
    if (tokens.size() != 3) {
      return util::ErrStatus("Invalid event_type_info: '%s'", line.c_str());
    }

    auto type = base::StringToUInt32(tokens[1]);
    if (!type) {
      return util::ErrStatus("Could not parse type in event_type_info: '%s'",
                             tokens[1].c_str());
    }
    auto config = base::StringToUInt64(tokens[2]);
    if (!config) {
      return util::ErrStatus("Could not parse config in event_type_info: '%s'",
                             tokens[2].c_str());
    }

    out.event_type_info.Insert({*type, *config}, std::move(tokens[0]));
  }

  return util::OkStatus();
}

util::Status ParseSimpleperfMetaInfoEntry(
    std::pair<std::string, std::string> entry,
    SimpleperfMetaInfo& out) {
  static constexpr char kEventTypeInfoKey[] = "event_type_info";
  if (entry.first == kEventTypeInfoKey) {
    return ParseEventTypeInfo(std::move(entry.second), out);
  }

  PERFETTO_CHECK(
      out.entries.Insert(std::move(entry.first), std::move(entry.second))
          .second);
  return util::OkStatus();
}

}  // namespace

// static
util::Status FeatureBuildId::Parse(::protozero::ConstBytes bytes,
                                   std::vector<FeatureBuildId>& out) {
  std::vector<FeatureBuildId> build_ids;
  PerfDataDecoder stream_decoder(bytes);
  PerfRecordData record;
  while (stream_decoder.ReadRecord(record)) {
    PerfDataDecoder decoder(record.payload);
    pid_t pid;
    ::protozero::ConstChars build_id;
    ::protozero::ConstChars filename;
    if (!decoder.ReadInteger(pid) || !decoder.ReadChars(24, build_id) ||
        !decoder.ReadChars(decoder.bytes_left(), filename)) {
      return util::ErrStatus("Failed to parse feature BuildId");
    }

    while (filename.size != 0 && filename.data[filename.size - 1] == 0) {
      --filename.size;
    }

    build_ids.push_back({pid, build_id.ToStdString(), filename.ToStdString()});
  }
  out = std::move(build_ids);
  return util::OkStatus();
}

// static
util::Status SimpleperfMetaInfo::Parse(::protozero::ConstBytes bytes,
                                       SimpleperfMetaInfo& out) {
  auto* it_end = reinterpret_cast<const char*>(bytes.data + bytes.size);
  for (auto* it = reinterpret_cast<const char*>(bytes.data); it != it_end;) {
    auto end = std::find(it, it_end, '\0');
    if (end == it_end) {
      return util::ErrStatus("Failed to read key from Simpleperf MetaInfo");
    }
    std::string key(it, end);
    it = end;
    ++it;
    if (it == it_end) {
      return util::ErrStatus("Missing value in Simpleperf MetaInfo");
    }
    end = std::find(it, it_end, '\0');
    if (end == it_end) {
      return util::ErrStatus("Failed to read value from Simpleperf MetaInfo");
    }
    std::string value(it, end);
    it = end;
    ++it;

    RETURN_IF_ERROR(ParseSimpleperfMetaInfoEntry(
        std::make_pair(std::move(key), std::move(value)), out));
  }
  return util::OkStatus();
}

// static
util::Status FeatureEventDescription::Parse(
    ::protozero::ConstBytes bytes,
    std::vector<FeatureEventDescription>& out) {
  PerfDataDecoder decoder(bytes);
  uint32_t nr;
  uint32_t attr_size;
  if (!decoder.ReadInteger(nr) || !decoder.ReadInteger(attr_size)) {
    return util::ErrStatus("Failed to parse header for PERF_EVENT_DESC");
  }

  std::vector<FeatureEventDescription> descriptions;
  descriptions.resize(nr);

  for (auto& desc : descriptions) {
    // Skip attr_size.
    // TODO: Do we need to parse the attr instead?
    if (!decoder.Advance(attr_size)) {
      return util::ErrStatus("Failed to advance attr_size for PERF_EVENT_DESC");
    }

    uint32_t nr_ids;
    if (!decoder.ReadInteger(nr_ids) ||
        !decoder.ReadString(desc.event_string)) {
      return util::ErrStatus(
          "Failed to parse descriptor header for  PERF_EVENT_DESC");
    }

    desc.ids.resize(nr_ids);
    for (uint64_t& id : desc.ids) {
      if (!decoder.ReadInteger(id)) {
        return util::ErrStatus("Failed to parse ids for PERF_EVENT_DESC");
      }
    }
  }
  out = std::move(descriptions);
  return util::OkStatus();
}

util::Status ParseFeatureSimpleperfFile2(
    ::protozero::ConstBytes bytes,
    std::function<util::Status(::protozero::ConstBytes)> cb) {
  PerfDataDecoder decoder(bytes);
  while (decoder.bytes_left() != 0) {
    uint32_t len;
    if (!decoder.ReadInteger(len)) {
      return base::ErrStatus("Failed to parse len in FEATURE_SIMPLEPERF_FILE2");
    }
    ::protozero::ConstBytes payload;
    if (!decoder.ReadBytes(len, payload)) {
      return base::ErrStatus(
          "Failed to parse payload in FEATURE_SIMPLEPERF_FILE2");
    }
    RETURN_IF_ERROR(cb(payload));
  }
  return util::OkStatus();
}

}  // namespace perf_file
}  // namespace trace_processor
}  // namespace perfetto
