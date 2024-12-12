/*
 * Copyright (C) 2024 The Android Open Source Project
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

#ifndef SRC_TOOLS_DUMMYPERF_PMU_H_
#define SRC_TOOLS_DUMMYPERF_PMU_H_

#include <linux/perf_event.h>
#include <cstdint>
#include <map>
#include <ostream>
#include <set>
#include <string>

#include "perfetto/ext/base/status_or.h"

namespace perfetto::perf {

struct PmuFormat {
  enum Config { kConfig, kConfig1, kConfig2, kConfig3 };
  Config config;
  uint64_t mask;

  base::StatusOr<uint64_t> ToConfig(uint64_t value) const;
};

struct Pmu {
  std::string path;
  uint32_t type;
  std::map<std::string, PmuFormat> format;
  std::set<uint32_t> cpu_mask;

  base::Status SetConfig(const std::map<std::string, uint64_t>& settings,
                         perf_event_attr& attr) const;
};

inline constexpr char kDevicesPath[] = "/sys/bus/event_source/devices/";
base::StatusOr<std::map<std::string, Pmu>> CollectPmu(std::string root);

}  // namespace perfetto::perf

#endif  // SRC_TOOLS_DUMMYPERF_PMU_H_
