/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_FUCHSIA_FUCHSIA_EXTENDED_TRACE_PARSER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_FUCHSIA_FUCHSIA_EXTENDED_TRACE_PARSER_H_

#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/importers/common/trace_parser.h"
#include "src/trace_processor/timestamped_trace_piece.h"

#include "src/trace_processor/importers/fuchsia/fuchsia_trace_parser.h"
#include "src/trace_processor/importers/fuchsia/fuchsia_trace_tokenizer.h"

namespace perfetto {
namespace trace_processor {

class TraceProcessorContext;

class FuchsiaExtendedTraceParser : public ChunkedTraceReader {
 public:
  explicit FuchsiaExtendedTraceParser(TraceProcessorContext*);
  ~FuchsiaExtendedTraceParser() override;

  util::Status Parse(std::unique_ptr<uint8_t[]>, size_t) override;
  void NotifyEndOfFile() override;

 private:
  TraceProcessorContext* const context_;

  enum State {
    kReadingHeader,
    kReadingFile,
    kReadingFilePadding,
    kReadingTerminator,
    kDone,
  } state_ = kReadingHeader;

  std::vector<uint8_t> header_buffer_;

  size_t current_file_size_ = 0;
  size_t current_file_read_ = 0;
  std::unique_ptr<ChunkedTraceReader> inner_reader_;

  size_t amount_of_padding_to_read_ = 0;
  size_t amount_of_padding_read_ = 0;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_FUCHSIA_FUCHSIA_EXTENDED_TRACE_PARSER_H_
