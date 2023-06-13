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

#ifndef SRC_TOOLS_PERF_ATTRIBUTES_H_
#define SRC_TOOLS_PERF_ATTRIBUTES_H_

#include <linux/perf_event.h>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"

namespace perfetto {
namespace tools {
namespace perf {
namespace protos {
class PerfFile;
}

class PerfFileReader;

class Attributes {
 public:
  base::Status Parse(PerfFileReader& reader);

  uint64_t common_sample_type() const { return common_sample_type_; }

  const perf_event_attr* Find(uint64_t id) const {
    auto it = id_mapping_.find(id);
    if (it == id_mapping_.end()) {
      return nullptr;
    }
    return it->second;
  }

  void FillProto(protos::PerfFile& file) const;

  const std::unordered_set<const perf_event_attr*>& attrs() const {
    return attrs_;
  }

 private:
  struct PerfEventAttrWithIds {
    perf_event_attr attr;
    std::vector<uint64_t> ids;
  };

  static base::StatusOr<std::vector<PerfEventAttrWithIds>> ReadAttrWithIds(
      PerfFileReader& reader);

  static uint64_t ComputeCommonSampleType(
      const std::vector<PerfEventAttrWithIds>& attrs);

  std::vector<PerfEventAttrWithIds> attr_with_ids_;
  std::unordered_map<uint64_t, const perf_event_attr*> id_mapping_;
  std::unordered_set<const perf_event_attr*> attrs_;
  uint64_t common_sample_type_;
};

}  // namespace perf
}  // namespace tools
}  // namespace perfetto

#endif  // SRC_TOOLS_PERF_ATTRIBUTES_H_
