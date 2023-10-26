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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_ATTRIBUTES_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_ATTRIBUTES_H_

#include <memory>
#include "local_perf_event.h"

#include "perfetto/ext/base/flat_hash_map.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/perf/file_header.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {

class Attributes {
 public:
  util::Status Parse(const TraceBlobView& blob, const FileHeader& file_header);

  Attributes();
  ~Attributes();

  uint64_t common_sample_type() const { return common_sample_type_; }

  const perf_event_attr* Find(uint64_t id) const {
    const auto* res = id_mapping_.Find(id);
    if (!res) {
      return nullptr;
    }
    return *res;
  }

  const base::FlatHashMap<uint64_t, const perf_event_attr*>& id_mapping()
      const {
    return id_mapping_;
  }

 private:
  struct PerfEventAttrWithIds {
    perf_event_attr attr;
    std::vector<uint64_t> ids;
  };

  static util::Status ReadAttrWithIds(const TraceBlobView& blob,
                                      const FileHeader& file_header,
                                      std::vector<PerfEventAttrWithIds>& out);

  static uint64_t ComputeCommonSampleType(
      const std::vector<PerfEventAttrWithIds>& attrs);

  util::Status Init(std::vector<PerfEventAttrWithIds> attr_with_ids);

  std::vector<PerfEventAttrWithIds> attr_with_ids_;
  base::FlatHashMap<uint64_t, const perf_event_attr*> id_mapping_;
  uint64_t common_sample_type_;
};

}  // namespace perf_file
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_ATTRIBUTES_H_
