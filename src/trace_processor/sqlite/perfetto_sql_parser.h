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

#ifndef SRC_TRACE_PROCESSOR_SQLITE_PERFETTO_SQL_PARSER_H_
#define SRC_TRACE_PROCESSOR_SQLITE_PERFETTO_SQL_PARSER_H_

#include <string_view>
#include <variant>

#include "perfetto/ext/base/status_or.h"
#include "src/trace_processor/sqlite/sqlite_tokenizer.h"

namespace perfetto {
namespace trace_processor {

// Parser for PerfettoSQL statements. This class provides an iterator-style
// interface for reading all PerfettoSQL statements from a block of SQL.
//
// Usage:
// PerfettoSqlParser parser(my_sql_string.c_str());
// for (auto r = parser.Next();; r = parser.Next()) {
//   RETURN_IF_ERROR(r.status());
//   if (std::get_if<PerfettoSqlParser::Eof>(&*r)) {
//     break;
//   }
//   // Handle r here
// }
class PerfettoSqlParser {
 public:
  // Indicates that the end of the SQL passed in the constructor has been
  // reached. Any further calls to Next will continue returning Eof.
  struct Eof {
    bool operator==(const Eof&) const { return true; }
  };
  // Indicates that the specified SQLite SQL was extracted directly from a
  // PerfettoSQL statement and should be directly executed with SQlite.
  struct SqliteSql {
    std::string_view sql;
    uint32_t global_pos;

    bool operator==(const SqliteSql& o) const {
      return sql == o.sql && global_pos == o.global_pos;
    }
  };
  using Result = std::variant<Eof, SqliteSql>;

  // Creates a new SQL parser with the a block of PerfettoSQL statements.
  // Concretely, the passed string can contain >1 statement.
  explicit PerfettoSqlParser(const char* sql);

  // Returns the next parsed string from the block of PerfettoSQL or a
  // base::ErrStatus if an error occurred during parsing.
  base::StatusOr<Result> Next();

 private:
  SqliteTokenizer tokenizer_;
  const char* start_ = nullptr;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_PERFETTO_SQL_PARSER_H_
