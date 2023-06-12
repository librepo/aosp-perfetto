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

#ifndef SRC_TOOLS_PERF_PERF_FILE_CONSTANTS_H_
#define SRC_TOOLS_PERF_PERF_FILE_CONSTANTS_H_

#include <linux/perf_event.h>
#include <array>
#include <functional>
#include <memory>
#include <string>
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/perf/perf.pb.h"

namespace perfetto {
namespace tools {
namespace perf {
namespace bin {
struct Section {
  uint64_t offset;
  uint64_t size;
  uint64_t end() const { return offset + size; }
  void FillProto(protos::Section& section) const;
};

struct FileHeader {
  static constexpr char PERF_MAGIC[] = "PERFILE2";
  char magic[sizeof(PERF_MAGIC) - 1];
  uint64_t header_size;
  uint64_t attr_size;
  Section attrs_section;
  Section data_section;
  Section event_types_section;
  std::array<uint64_t, 4> features;
  void FillProto(protos::FileHeader& header) const;
  size_t num_attrs() const { return attrs_section.size / attr_size; }
};

void FillProto(const perf_event_attr& attr, protos::PerfEventAttr& proto);
protos::FeatureId ToFeatureId(uint8_t id);

}  // namespace bin
}  // namespace perf
}  // namespace tools
}  // namespace perfetto

#endif  // SRC_TOOLS_PERF_PERF_FILE_CONSTANTS_H_
