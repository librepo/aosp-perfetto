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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_ZIP_ZIP_TRACE_READER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_ZIP_ZIP_TRACE_READER_H_

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "perfetto/ext/base/string_view.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/forwarding_trace_parser.h"
#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/types/trace_type.h"
#include "src/trace_processor/util/zip_reader.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class ZipTraceReader : public ChunkedTraceReader {
 public:
  explicit ZipTraceReader(TraceProcessorContext* context) : context_(context) {}
  ~ZipTraceReader() override;

  // ChunkedTraceReader implementation
  util::Status Parse(TraceBlobView) override;
  void NotifyEndOfFile() override;

 private:
  struct Entry {
    static base::StatusOr<Entry> Create(const util::ZipFile& file,
                                        size_t index);
    bool operator<(const Entry& rhs) const;

    std::string name;
    size_t index = 0;
    TraceType trace_type;
    TraceBlobView uncompressed_data;
    bool has_symbols = false;
  };

  base::Status NotifyEndOfFileImpl();
  base::StatusOr<std::vector<Entry>> ExtractEntries(
      std::vector<util::ZipFile> files) const;
  base::Status ParseEntry(Entry entry);

  TraceProcessorContext* const context_;
  util::ZipReader zip_reader_;
  std::vector<std::unique_ptr<ForwardingTraceParser>> parsers_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_ZIP_ZIP_TRACE_READER_H_
