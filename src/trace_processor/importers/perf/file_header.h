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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_FILE_HEADER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_FILE_HEADER_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <type_traits>
#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
namespace perfetto {
namespace trace_processor {
namespace perf_file {

struct Section {
  static constexpr uint64_t kSize = 16;
  uint64_t offset;
  uint64_t size;
  uint64_t end() const { return offset + size; }
};

// class PerfFileView {
//  public:
//   PerfFileView(TraceBlobView* file_view, size_t file_offset)
//       : file_offset_(file_offset), file_view_(*file_view) {}

//   bool SeekSection(const Section& section, ::protozero::ConstBytes& out)
//   const;

//  private:
//   size_t file_offset_;
//   TraceBlobView& file_view_;
// };

class FileHeader {
 public:
  static constexpr uint64_t kSize = 104;
  static util::Status Parse(const TraceBlobView& view,
                            std::unique_ptr<FileHeader>& out);

  ~FileHeader();

  const Section& attrs_section() const { return attrs_section_; }
  const Section& data_section() const { return data_section_; }
  const Section& feature_headers_section() const {
    return feature_headers_section_;
  }

  uint64_t attr_size() const { return attr_size_; }
  size_t num_attrs() const { return attrs_section_.size / attr_size_; }

  const std::set<uint8_t>& feature_ids() const { return feature_ids_; }

 private:
  static constexpr char kPerfMagic[] = "PERFILE2";

  FileHeader();

  uint64_t attr_size_;
  Section attrs_section_;
  Section data_section_;
  Section event_types_section_;
  Section feature_headers_section_;
  std::set<uint8_t> feature_ids_;
};

}  // namespace perf_file
}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_FILE_HEADER_H_
