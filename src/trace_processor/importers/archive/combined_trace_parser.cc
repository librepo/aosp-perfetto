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

#include "src/trace_processor/importers/archive/combined_trace_parser.h"

#include <memory>

#include "perfetto/base/logging.h"
#include "src/trace_processor/forwarding_trace_parser.h"
#include "src/trace_processor/importers/common/trace_file_tracker.h"
#include "src/trace_processor/storage/trace_storage.h"
#include "src/trace_processor/tables/metadata_tables_py.h"
#include "src/trace_processor/types/trace_processor_context.h"
#include "src/trace_processor/util/status_macros.h"

namespace perfetto::trace_processor {

TraceFile::~TraceFile() = default;

void CombinedTraceParser::AddTraceFile(tables::TraceFileTable::Id id,
                                       TraceType type,
                                       std::unique_ptr<TraceFile> file) {
  std::string name;
  if (auto name_id = context_->storage->trace_file_table().FindById(id)->name();
      name_id.has_value()) {
    name = context_->storage->GetString(*name_id).ToStdString();
  }
  PERFETTO_CHECK(
      trace_files_
          .emplace(Entry{std::move(name), trace_files_.size(), type, id},
                   std::move(file))
          .second);
}

base::Status CombinedTraceParser::ParseAll() {
  for (auto& [entry, trace_file] : trace_files_) {
    auto chunk_reader =
        std::make_unique<ForwardingTraceParser>(context_, entry.id);
    auto& parser = *chunk_reader;
    context_->chunk_readers.push_back(std::move(chunk_reader));

    RETURN_IF_ERROR(trace_file->SendToReader(parser));

    // Make sure the ForwardingTraceParser determined the same trace type as we
    // did.
    PERFETTO_CHECK(parser.trace_type() == entry.trace_type);
    trace_file.reset();
  }
  trace_files_.clear();
  return base::OkStatus();
}

bool CombinedTraceParser::Entry::operator<(const Entry& rhs) const {
  // Traces with symbols should be the last ones to be read.
  // TODO(carlscab): Proto traces with just ModuleSymbols packets should be an
  // exception. We actually need those are the very end (once whe have all the
  // Frames). Alternatively we could build a map address -> symbol during
  // tokenization and use this during parsing to resolve symbols.
  if (trace_type == kSymbolsTraceType) {
    return false;
  }
  if (rhs.trace_type == kSymbolsTraceType) {
    return true;
  }

  // Proto traces should always parsed first as they might contains clock sync
  // data needed to correctly parse other traces.
  if (rhs.trace_type == TraceType::kProtoTraceType) {
    return false;
  }
  if (trace_type == TraceType::kProtoTraceType) {
    return true;
  }

  if (rhs.trace_type == TraceType::kGzipTraceType) {
    return false;
  }
  if (trace_type == TraceType::kGzipTraceType) {
    return true;
  }

  return std::tie(name, index) < std::tie(rhs.name, rhs.index);
}

}  // namespace perfetto::trace_processor
