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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_PERFETTO_SQL_TRANSPILER_H_
#define SRC_TRACE_PROCESSOR_SQLITE_PERFETTO_SQL_TRANSPILER_H_

#include <optional>
#include <variant>
#include <vector>

#include "perfetto/base/status.h"
#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/sqlite/sqlite_tokenizer.h"

namespace perfetto {
namespace trace_processor {

class PerfettoSqlTranspiler {
 public:
  struct TranspileResult {
    std::string transpiled;
    std::vector<std::string> bind_parameters;
  };

  base::StatusOr<TranspileResult> Transpile(const char* sql, const char** tail);

 private:
  base::StatusOr<TranspileResult> TranspileInternal();
  base::StatusOr<TranspileResult> TranspileCreatePerfettoFunction();
  base::StatusOr<TranspileResult> TranspileCreatePerfettoTable();
  SqliteTokenizer tokenizer_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_PERFETTO_SQL_TRANSPILER_H_
