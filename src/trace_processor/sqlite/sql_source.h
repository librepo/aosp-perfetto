/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_SQL_SOURCE_H_
#define SRC_TRACE_PROCESSOR_SQLITE_SQL_SOURCE_H_

#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "src/trace_processor/sqlite/raw_sql_source.h"

namespace perfetto {
namespace trace_processor {

// An SQL string (potentially expanded) which retains context about all
// expansions. This allows generating error messages which contain full context
// about exactly where the error happened and any expansions (macro, inline
// functions) which may have happened.
class SqlSource {
 public:
  // Returns the this SqlSource instance as a string which can be appended as a
  // "traceback" to an error message. Callers can pass an optional |offset|
  // parameter which indicates the exact location of the error in the SQL
  // string.
  //
  // Specifically, this string will include:
  //  a) context about the source of the SQL
  //  b) line and column number of the error
  //  c) a snippet of the SQL and a caret (^) character pointing to the location
  //     of the error.
  std::string AsTraceback(std::optional<uint32_t> offset) const;

  // Returns the SQL backing this SqlSource instance;
  const std::string& sql() const { return sql_; }

 private:
  struct ExpansionNode {
    uint32_t offset = 0;
    uint32_t length = 0;
    RawSqlSource raw_source;
    std::vector<ExpansionNode> children;
  };

  std::string sql_;
  ExpansionNode root_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_SQL_SOURCE_H_
