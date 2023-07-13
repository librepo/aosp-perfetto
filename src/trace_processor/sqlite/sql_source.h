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

namespace perfetto {
namespace trace_processor {

// An SQL string which retains knowledge of the source of the SQL (i.e. stdlib
// module, ExecuteQuery etc).
class SqlSource {
 public:
  class ReplacementBuilder;

  // Creates a SqlSource instance wrapping SQL passed to
  // |TraceProcessor::ExecuteQuery|.
  static SqlSource FromExecuteQuery(std::string sql);

  // Creates a SqlSource instance wrapping SQL executed when running a metric.
  static SqlSource FromMetric(std::string sql, const std::string& metric_file);

  // Creates a SqlSource instance wrapping SQL executed when running a metric
  // file (i.e. with RUN_METRIC).
  static SqlSource FromMetricFile(std::string sql,
                                  const std::string& metric_file);

  // Creates a SqlSource instance wrapping SQL executed when importing a module.
  static SqlSource FromModuleImport(std::string sql, const std::string& module);

  // Creates a SqlSource instance wrapping SQL executed when running a function.
  static SqlSource FromFunction(std::string sql, const std::string& function);

  // Creates a SqlSource instance wrapping SQL executed when executing a SPAN
  // JOIN.
  static SqlSource FromSpanJoin(std::string sql,
                                const std::string& span_join_table);

  // Creates a SqlSource instance wrapping a user provided SQL but executing
  // some trace processor internal SQL.
  //
  // Note: |user| must NOT have any replacements.
  static SqlSource FromInternalSql(SqlSource user, std::string internal_sql);

  // Creates a SqlSource instance with the SQL taken as a substring starting
  // at |offset| with |len| characters.
  SqlSource Substr(uint32_t offset, uint32_t len) const;

  // Returns the this RawSqlSource instance as a string which can be appended as
  // a "traceback" frame to an error message. Callers can pass an optional
  // |offset| parameter which indicates the exact location of the error in the
  // SQL string.
  //
  // Specifically, this string will include:
  //  a) context about the source of the SQL
  //  b) line and column number of the error
  //  c) a snippet of the SQL and a caret (^) character pointing to the location
  //     of the error.
  std::string AsTraceback(std::optional<uint32_t> offset) const;

  // Returns the SQL backing this SqlSource instance;
  const std::string& sql() const { return expanded_sql_; }

 private:
  struct Frame {
    std::string name;
    std::string sql;
    bool include_traceback_header = false;
    uint32_t line = 1;
    uint32_t col = 1;

    Frame Substr(uint32_t offset, uint32_t len) const;
    std::string AsTracebackFrame(uint32_t offset) const;
  };
  struct ReplacementNode {
    uint32_t offset = 0;
    uint32_t length = 0;
    Frame frame;
    std::vector<ReplacementNode> children;
  };

  SqlSource() = default;
  SqlSource(std::string sql, std::string name, bool include_traceback_header);

  std::string TracebackFromNode(const ReplacementNode& node,
                                uint32_t offset) const;

  std::string expanded_sql_;
  Frame root_;
  std::vector<ReplacementNode> children_;
};

class SqlSource::ReplacementBuilder {
 public:
  explicit ReplacementBuilder(SqlSource);
  void Replace(uint32_t offset, uint32_t size, SqlSource);
  SqlSource Build() &&;

 private:
  SqlSource source_;
};

}  // namespace trace_processor
}  // namespace perfetto

#endif  // SRC_TRACE_PROCESSOR_SQLITE_SQL_SOURCE_H_
