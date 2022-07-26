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

#ifndef SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BUGREPORT_PARSER_H_
#define SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BUGREPORT_PARSER_H_

#include <stdint.h>

#include <string>
#include <utility>
#include <vector>

#include "perfetto/ext/base/string_view.h"
#include "src/trace_processor/importers/common/chunked_trace_reader.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace perfetto {
namespace trace_processor {

namespace util {
class ZipReader;
}

class TraceProcessorContext;

class AndroidBugreportParser : public ChunkedTraceReader {
 public:
  explicit AndroidBugreportParser(TraceProcessorContext*);
  ~AndroidBugreportParser() override;

  // ChunkedTraceReader implementation.
  util::Status Parse(TraceBlobView) override;
  void NotifyEndOfFile() override;

 private:
  struct LogEvent {
    int64_t ts;  // Nanoseconds since Epoch.
    uint32_t pid;
    uint32_t tid;
    char level;
    StringId tag;
    StringId msg;

    bool operator<(const LogEvent& o) const { return ts < o.ts; }
  };

  void ParseLogcat();
  void ParseLogcatLinesBatchInto(std::vector<base::StringView>,
                                 std::vector<LogEvent>*);
  void InsertSortedEventsIntoLogsTable(std::vector<LogEvent>);

  TraceProcessorContext* const context_;
  std::unique_ptr<util::ZipReader> zip_reader_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_IMPORTERS_ANDROID_BUGREPORT_ANDROID_BUGREPORT_PARSER_H_
