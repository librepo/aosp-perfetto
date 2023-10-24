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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_READER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_READER_H_

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>
#include "local_perf_event.h"

#include "perfetto/protozero/field.h"
#include "perfetto/trace_processor/status.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/importers/perf/features.h"
#include "src/trace_processor/importers/perf/file_header.h"
#include "src/trace_processor/importers/perf/perf_record_tokenizer.h"

namespace perfetto {
namespace trace_processor {
namespace perf_file {
class Attributes;
class FileHeader;
class PerfFileView;
}  // namespace perf_file

class TraceProcessorContext;

class PerfDataReader : public ChunkedTraceReader {
 public:
  explicit PerfDataReader(TraceProcessorContext* context);
  ~PerfDataReader() override;
  util::Status Parse(TraceBlobView) override;
  void NotifyEndOfFile() override;

 private:
  enum class State {
    kUninitialized,
    kParsingRecords,
    kParsingFeatureSections,
    kParsingFeatures,
    kDone,
  };

  util::Status Init(const TraceBlobView& blob);

  perf_file::Section GetCurrentSection() const;

  bool NeedsSeek() const {
    return GetCurrentSection().offset > current_file_offset_;
  }

  TraceBlobView Seek(TraceBlobView blob);

  util::Status ParseRecords(TraceBlobView blob, bool is_last);
  util::Status ParseFeatureSections(TraceBlobView blob, bool is_last);
  util::Status ParseFeatures(TraceBlobView blob, bool is_last);
  perf_file::Section GetFeaturePayloadSection() const;
  util::Status ParseFeature(uint8_t feature_id, ::protozero::ConstBytes bytes);

  TraceProcessorContext* context_;
  State state_{State::kUninitialized};
  std::unique_ptr<perf_file::FileHeader> header_;
  perf_file::Attributes attributes_;
  MappingTracker mapping_tracker_{context_};
  PerfRecordTokenizer record_tokenizer_{context_, &attributes_,
                                        &mapping_tracker_};
  uint64_t current_file_offset_{0};
  std::optional<perf_event_header> inflight_header_;
  std::vector<uint8_t> inflight_bytes_;
  std::vector<std::pair<uint8_t, perf_file::Section>> feature_sections_;
  std::optional<size_t> current_feature_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_PERF_PERF_DATA_READER_H_
