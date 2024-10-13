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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_TAR_TAR_TRACE_READER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_TAR_TAR_TRACE_READER_H_

#include <cstddef>
#include <variant>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/forwarding_trace_parser.h"
#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/trace_blob_view_reader.h"

namespace perfetto::trace_processor::tar_importer {

class TarTraceReader : public ChunkedTraceReader {
 public:
  explicit TarTraceReader(TraceProcessorContext* context);
  ~TarTraceReader() override;

  // ChunkedTraceReader implementation
  base::Status Parse(TraceBlobView) override;
  base::Status NotifyEndOfFile() override;

 private:
  using Iterator = util::TraceBlobViewReader::Iterator;
  struct HeaderState {};
  struct FileState {
    size_t size;
    size_t remaining;
    ForwardingTraceParser* parser;
  };
  using State = std::variant<HeaderState, FileState>;

  base::StatusOr<bool> ParseHeader(Iterator&);
  base::StatusOr<bool> ParseContents(Iterator&);

  TraceProcessorContext* const context_;
  util::TraceBlobViewReader reader_;
  State state_ = HeaderState();
};

}  // namespace perfetto::trace_processor::tar_importer

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_TAR_TAR_TRACE_READER_H_
