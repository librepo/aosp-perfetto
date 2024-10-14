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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_ARCHIVE_COMBINED_TRACE_PARSER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_ARCHIVE_COMBINED_TRACE_PARSER_H_

#include <map>
#include <memory>
#include <string>

#include "perfetto/base/status.h"
#include "src/trace_processor/tables/metadata_tables_py.h"
#include "src/trace_processor/util/trace_type.h"

namespace perfetto::trace_processor {

class ChunkedTraceReader;
class TraceFile;
class TraceProcessorContext;

class TraceFile {
 public:
  virtual ~TraceFile();
  virtual base::Status SendToReader(ChunkedTraceReader& reader) = 0;
};

// Helper class to collect various traces, determine a proper tokenization
// order and then send them for tokenization. This class is helpful in dealing
// with archive type traces (zip, tar files) that need look at all the files
// contained in them before sending them in proper order for tokenization.
class CombinedTraceParser {
 public:
  explicit CombinedTraceParser(TraceProcessorContext* context)
      : context_(context) {}
  void AddTraceFile(tables::TraceFileTable::Id id,
                    TraceType type,
                    std::unique_ptr<TraceFile> file);
  base::Status ParseAll();

 private:
  struct Entry {
    // File name. Used to break ties.
    std::string name;
    // Position. Used to break ties.
    size_t index;
    // Trace type. This is the main attribute traces are ordered by. Proto
    // traces are always parsed first as they might contains clock sync
    // data needed to correctly parse other traces.
    TraceType trace_type;
    // Comparator used to determine the order in which files in the ZIP will be
    // read.
    tables::TraceFileTable::Id id;
    bool operator<(const Entry& rhs) const;
  };

  TraceProcessorContext* const context_;
  std::map<Entry, std::unique_ptr<TraceFile>> trace_files_;
};

}  // namespace perfetto::trace_processor

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_ARCHIVE_COMBINED_TRACE_PARSER_H_
