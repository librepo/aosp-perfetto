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

#ifndef SRC_TOOLS_PERF_PERF_FILE_READER_H_
#define SRC_TOOLS_PERF_PERF_FILE_READER_H_

#include <linux/perf_event.h>
#include <cstddef>
#include <type_traits>
#include <unordered_map>
#include <vector>
#include "perfetto/base/status.h"
#include "perfetto/ext/base/scoped_file.h"
#include "perfetto/ext/base/status_or.h"
#include "protos/perfetto/perf/perf.pb.h"
#include "src/tools/perf/perf_file_constants.h"

namespace perfetto {
namespace tools {
namespace perf {

class GenericReader {
 public:
  GenericReader() = default;
  GenericReader(GenericReader&&) = default;
  virtual ~GenericReader();

  template <class T>
  base::Status ReadVector(std::vector<T>& dest) {
    static_assert(std::has_unique_object_representations_v<T>);
    return Read(dest.data(), sizeof(T) * dest.size());
  }

  template <class T>
  base::Status ReadValue(T& dest) {
    static_assert(std::has_unique_object_representations_v<T>);
    return Read(&dest, sizeof(dest));
  }

  base::Status ReadPerfEventAttr(perf_event_attr& dest, size_t attr_size);
  base::Status ReadPerfHeaderString(std::string& out);

  virtual base::Status Read(void* dest, size_t dest_size) = 0;
  virtual base::Status Ignore(size_t num_bytes) = 0;
};

class PerfFileReader final : public GenericReader {
 public:
  static base::StatusOr<PerfFileReader> Create(base::ScopedFile fd);

  void FillProto(protos::FileHeader& header);

  base::Status Ignore(size_t num_bytes) override;
  base::Status Read(void* dest, size_t dest_size) override;

  const bin::FileHeader& header() const { return header_; }

  base::Status Seek(const bin::Section& section);

  uint64_t bytes_left() const { return bytes_left_; }

  const std::unordered_map<protos::FeatureId, bin::Section>& feature_sections()
      const {
    return feature_sections_;
  }

 private:
  explicit PerfFileReader(base::ScopedFile fd);
  base::Status Init();
  base::Status InitFeatureSections();
  base::Status ValidateHeader(const bin::FileHeader& header) const;
  base::Status ValidateSection(const bin::Section& section) const;
  base::Status ReadSection(bin::Section& section);

  base::ScopedFile fd_;
  uint64_t file_size_;
  bin::FileHeader header_;
  std::unordered_map<protos::FeatureId, bin::Section> feature_sections_;
  uint64_t bytes_left_;
};

class RecordReader final : public GenericReader {
 public:
  explicit RecordReader(PerfFileReader* reader);

  const perf_event_header& header() const { return record_header_; }

  bool has_more_records() const {
    return (reader_.bytes_left() - record_bytes_left_) != 0;
  }

  size_t bytes_left() const { return record_bytes_left_; }

  base::Status NextRecord();

  base::Status SkipToEndOfRecord();

  base::Status Ignore(size_t num_bytes) override;
  base::Status Read(void* dest, size_t dest_size) override;

 private:
  PerfFileReader& reader_;
  size_t record_bytes_left_;
  perf_event_header record_header_;
};

}  // namespace perf
}  // namespace tools
}  // namespace perfetto

#endif  // SRC_TOOLS_PERF_PERF_FILE_READER_H_
