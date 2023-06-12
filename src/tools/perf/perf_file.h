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

#ifndef SRC_TOOLS_PERF_PERF_FILE_H_
#define SRC_TOOLS_PERF_PERF_FILE_H_

#include <linux/perf_event.h>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "src/tools/perf/attributes.h"
#include "src/tools/perf/features.h"
#include "src/tools/perf/perf_file_reader.h"

namespace perfetto {
namespace tools {
namespace perf {

class RecordVisitor {
 public:
  virtual ~RecordVisitor();

  virtual base::Status PerfSample(protos::PerfSample perf_sample) = 0;
  virtual base::Status Mmap(protos::Mmap mmap) = 0;
  virtual base::Status Mmap2(protos::Mmap2 mmap2) = 0;
};

class PerfFile {
 public:
  static base::StatusOr<std::unique_ptr<PerfFile>> Open(
      const std::string& filename);

  ~PerfFile();

  base::Status ForEachRecord(RecordVisitor& visitor);

  base::StatusOr<std::string> Dump();

  const Attributes& attributes() const { return attributes_; }
  const protos::Features& features() const { return features_.features(); }

  std::optional<std::string> GetCounterName(const perf_event_attr* attr) const;

 private:
  class PerfEventAttrNameResolver {
   public:
    explicit PerfEventAttrNameResolver(const PerfFile& file);
    std::optional<std::string> FindName(const perf_event_attr* attr) const;

   private:
    void AddNamesFrom(const protos::HeaderEventDescriptor& desc);
    void AddNamesFrom(const protos::SimpleperfMetaInfo& meta_info);
    std::unordered_map<const perf_event_attr*, std::optional<std::string>>
        names_;
  };

  explicit PerfFile(PerfFileReader reader);
  base::Status Init();
  base::Status ParsePerfSample(RecordReader& reader,
                               protos::PerfSample& sample) const;
  base::Status ParseMmap(RecordReader& reader, protos::Mmap& mmap) const;
  base::Status ParseMmap2(RecordReader& reader, protos::Mmap2& mmap) const;

  PerfFileReader reader_;
  Attributes attributes_;
  Features features_;
  std::unique_ptr<PerfEventAttrNameResolver> name_resolver_;
};

}  // namespace perf
}  // namespace tools
}  // namespace perfetto

#endif  // SRC_TOOLS_PERF_PERF_FILE_H_
