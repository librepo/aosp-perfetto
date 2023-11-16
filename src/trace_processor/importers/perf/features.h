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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_FEATURES_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_FEATURES_H_

#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>
#include "local_perf_event.h"

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {

enum class FeatureId : uint8_t {
  kReserved = 0,
  kTracingData = 1,
  kBuildId = 2,
  kHostname = 3,
  kOsRelease = 4,
  kVersion = 5,
  kArch = 6,
  kNrCpus = 7,
  kCpuDesc = 8,
  kCpuId = 9,
  kTotalMem = 10,
  kCmdLine = 11,
  kEventDesc = 12,
  kCpuTopology = 13,
  kNumaTopology = 14,
  kBranchStack = 15,
  kPmuMappings = 16,
  kGroupDesc = 17,
  kAuxTrace = 18,
  kStat = 19,
  kCache = 20,
  kSampleTime = 21,
  kSampleTopology = 22,
  kClockId = 23,
  kDirFormat = 24,
  kBpfProgInfo = 25,
  kBpfBtf = 26,
  kCompressed = 27,
  kCpuPumCaps = 28,
  kClockData = 29,
  kHybridTopology = 30,
  kPmuCaps = 31,
  kSimpleperfFile = 128,
  kSimpleperfMetaInfo = 129,
  kSimpleperfFile2 = 132,
  kMax = std::numeric_limits<uint8_t>::max(),
};

struct FeatureBuildId {
  static util::Status Parse(::protozero::ConstBytes bytes,
                            std::vector<FeatureBuildId>& out);
  int32_t pid;
  std::string build_id;
  std::string filename;
};

struct FeatureEventDescription {
  static util::Status Parse(::protozero::ConstBytes bytes,
                            std::vector<FeatureEventDescription>& out);
  perf_event_attr attr;
  std::string event_string;
  std::vector<uint64_t> ids;
};

struct SimpleperfMetaInfo {
  static util::Status Parse(::protozero::ConstBytes bytes,
                            SimpleperfMetaInfo& out);
  base::FlatHashMap<std::string, std::string> entries;
  struct EventTypeAndConfig {
    uint32_t type;
    uint64_t config;
    bool operator==(const EventTypeAndConfig& other) {
      return type == other.type && config == other.config;
    }
    bool operator!=(const EventTypeAndConfig& other) {
      return !(*this == other);
    }
  };
  using EventName = std::string;
  base::FlatHashMap<EventTypeAndConfig, EventName> event_type_info;
};

util::Status ParseFeatureSimpleperfFile2(
    ::protozero::ConstBytes bytes,
    std::function<util::Status(::protozero::ConstBytes)> cb);

}  // namespace perf_file
}  // namespace trace_processor
}  // namespace perfetto

template <>
struct std::hash<perfetto::trace_processor::perf_file::SimpleperfMetaInfo::
                     EventTypeAndConfig> {
  size_t operator()(const perfetto::trace_processor::perf_file::
                        SimpleperfMetaInfo::EventTypeAndConfig& arg) const {
    return perfetto::base::Hasher::Combine(arg.config, arg.type);
  }
};

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_FEATURES_H_
